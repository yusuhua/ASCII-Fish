/**
 * @file af_display.h
 * @brief Zero-copy ping-pong strip-DMA display driver for 1.3" 240x240 ST7789V.
 *
 * Thread safety: all public operations synchronize through a static FreeRTOS mutex.
 * Call `af_display_begin_frame()` before one or more `af_display_submit_strip()` calls
 * and finish with `af_display_end_frame()`.
 */

#ifndef AF_DISPLAY_H
#define AF_DISPLAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "af_board.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ========================================================================== */
/* Data Structures                                                            */
/* ========================================================================== */

/**
 * @brief Immutable panel geometry and color format reported by the display driver.
 */
typedef struct {
    const char *panel_name;       ///< Static panel description string
    uint16_t    disp_w_px;        ///< Logical display width (px)
    uint16_t    disp_h_px;        ///< Logical display height (px)
    uint32_t    phys_w_um;        ///< Physical active width (um)
    uint32_t    phys_h_um;        ///< Physical active height (um)
    uint16_t    strip_h_px;       ///< Horizontal DMA strip height (px)
    uint32_t    max_strip_pixels; ///< Capacity of each DMA strip buffer (`uint16_t` pixels)
    bool        rgb565_big_endian;///< True when panel expects byte-swapped SPI RGB565
} af_display_info_t;

/**
 * @brief Frame and SPI DMA timing telemetry snapshot.
 */
typedef struct {
    uint32_t frames_rendered;   ///< Total completed frames (`af_display_end_frame()`)
    uint16_t last_strips;       ///< Strip count submitted in most recent frame
    uint32_t last_dma_wait_us;  ///< Cumulative CPU time waiting on DMA in last frame (us)
    uint32_t last_frame_us;     ///< Elapsed duration of last frame (us)
} af_display_stats_t;

/**
 * @brief Startup configuration for `af_display_init()` (all zeros selects defaults).
 */
typedef struct {
    bool        use_custom_orient; ///< False uses `AF_ORIENT_DEFAULT`; true uses `initial_orient`
    af_orient_e initial_orient;    ///< Explicit orientation when `use_custom_orient == true`
    uint32_t    spi_hz;            ///< SPI pixel clock (Hz); 0 selects `AF_BOARD_LCD_SPI_HZ`
} af_display_config_t;

/* ========================================================================== */
/* Public API                                                                 */
/* ========================================================================== */

/**
 * @brief Initialize SPI2 bus, calibrated ST7789V registers, and ping-pong DMA buffers.
 *
 * Clears the entire LCD GRAM to `#000000` before turning output ON to eliminate
 * power-on snow. Rolls back all resources if any step fails. Idempotent if initialized.
 *
 * @param[in] config Optional configuration; pass NULL for board defaults.
 * @return ESP_OK on success.
 * @return ESP_ERR_INVALID_ARG if `use_custom_orient` specifies an out-of-range preset.
 * @return ESP_ERR_NO_MEM if DMA strip buffers or RTOS primitives fail allocation.
 * @return Underlying `esp_err_t` if SPI or LCD panel initialization fails.
 */
esp_err_t af_display_init(const af_display_config_t *config);

/**
 * @brief Power off display, drain pending DMA, release SPI bus, and free DMA buffers.
 *
 * Idempotent; safe to call when not initialized.
 *
 * @return ESP_OK on success.
 */
esp_err_t af_display_deinit(void);

/**
 * @brief Query whether the display driver is initialized.
 *
 * @return True if initialized; false otherwise.
 */
bool af_display_is_ready(void);

/**
 * @brief Copy active display geometry into caller-supplied struct.
 *
 * @param[out] out_info Destination info struct (must not be NULL).
 * @return ESP_OK on success.
 * @return ESP_ERR_INVALID_ARG if `out_info` is NULL.
 * @return ESP_ERR_INVALID_STATE if not initialized.
 */
esp_err_t af_display_get_info(af_display_info_t *out_info);

/**
 * @brief Retrieve the two internal `MALLOC_CAP_DMA` ping-pong strip buffers.
 *
 * @param[out] out_buf_a      Receives pointer to strip buffer A (must not be NULL).
 * @param[out] out_buf_b      Receives pointer to strip buffer B (must not be NULL).
 * @param[out] out_max_pixels Optional pixel capacity per buffer (`uint16_t` count).
 * @return ESP_OK on success.
 * @return ESP_ERR_INVALID_ARG if `out_buf_a` or `out_buf_b` is NULL.
 * @return ESP_ERR_INVALID_STATE if not initialized.
 */
esp_err_t af_display_get_dma_buffers(uint16_t **out_buf_a,
                                     uint16_t **out_buf_b,
                                     uint32_t *out_max_pixels);

/**
 * @brief Acquire exclusive frame lock before submitting horizontal strips.
 *
 * @param[in] timeout_ms Lock timeout in ms (`UINT32_MAX` = wait forever).
 * @return ESP_OK on success.
 * @return ESP_ERR_INVALID_STATE if uninitialized or already inside a frame.
 * @return ESP_ERR_TIMEOUT if frame lock could not be acquired in time.
 */
esp_err_t af_display_begin_frame(uint32_t timeout_ms);

/**
 * @brief Submit one rectangular strip for asynchronous SPI DMA transfer.
 *
 * @param[in] x             Left coordinate `[0 .. disp_w_px - 1]` (px).
 * @param[in] y             Top coordinate `[0 .. disp_h_px - 1]` (px).
 * @param[in] w             Width in pixels (`> 0`, `x + w <= disp_w_px`).
 * @param[in] h             Height in pixels (`> 0`, `y + h <= disp_h_px`).
 * @param[in] rgb565_be_buf DMA-capable big-endian RGB565 pixel buffer (`w * h` pixels).
 * @return ESP_OK on success.
 * @return ESP_ERR_INVALID_ARG if pointer or bounds are invalid.
 * @return ESP_ERR_INVALID_SIZE if `w * h > max_strip_pixels`.
 * @return ESP_ERR_INVALID_STATE if not called inside `begin_frame()`..`end_frame()`.
 * @return Underlying `esp_err_t` on LCD draw failure.
 */
esp_err_t af_display_submit_strip(uint16_t x,
                                  uint16_t y,
                                  uint16_t w,
                                  uint16_t h,
                                  const uint16_t *rgb565_be_buf);

/**
 * @brief Drain final in-flight DMA strip, record telemetry, and release frame lock.
 *
 * @return ESP_OK on success.
 * @return ESP_ERR_INVALID_STATE if not initialized or not inside an active frame.
 */
esp_err_t af_display_end_frame(void);

/**
 * @brief Synchronously fill the entire LCD GRAM with one big-endian RGB565 color.
 *
 * @param[in] rgb565_be Big-endian RGB565 fill color (`0x0000` = transparent black).
 * @return ESP_OK on success.
 * @return ESP_ERR_INVALID_STATE if uninitialized or currently inside a frame.
 * @return Underlying `esp_err_t` on SPI transfer failure.
 */
esp_err_t af_display_clear(uint16_t rgb565_be);

/**
 * @brief Atomically switch `ST7789V` mirror/swap flags and `x/y_gap` offsets.
 *
 * @param[in] orient Target orientation preset (`0..7`).
 * @return ESP_OK on success.
 * @return ESP_ERR_INVALID_ARG if `orient` is out of range.
 * @return ESP_ERR_INVALID_STATE if uninitialized or called mid-frame.
 * @return Underlying `esp_err_t` on LCD register update failure.
 */
esp_err_t af_display_set_orient(af_orient_e orient);

/**
 * @brief Return the currently active orientation preset.
 *
 * @return Active `af_orient_e` (or `AF_ORIENT_DEFAULT` if uninitialized).
 */
af_orient_e af_display_get_orient(void);

/**
 * @brief Copy latest frame and DMA timing telemetry counters.
 *
 * @param[out] out_stats Destination stats struct (must not be NULL).
 * @return ESP_OK on success.
 * @return ESP_ERR_INVALID_ARG if `out_stats` is NULL.
 * @return ESP_ERR_INVALID_STATE if not initialized.
 */
esp_err_t af_display_get_stats(af_display_stats_t *out_stats);

#ifdef __cplusplus
}
#endif

#endif /* AF_DISPLAY_H */
