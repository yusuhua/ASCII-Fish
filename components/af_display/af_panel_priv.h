/**
 * @file af_panel_priv.h
 * @brief Internal panel controller interface for `af_display`.
 */

#ifndef AF_PANEL_PRIV_H
#define AF_PANEL_PRIV_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_lcd_types.h"
#include "af_board.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Resolved panel `MADCTL` mirror flags and GRAM offset tuple.
 */
typedef struct {
    bool    mirror_x; ///< Horizontal mirror flag
    bool    mirror_y; ///< Vertical mirror flag
    bool    swap_xy;  ///< X/Y axis transpose flag
    int32_t x_gap;    ///< GRAM X offset (px)
    int32_t y_gap;    ///< GRAM Y offset (px)
} af_panel_orient_params_t;

/**
 * @brief Internal panel operations vtable.
 */
typedef struct {
    const char *name; ///< Static panel name string
    esp_err_t (*create_panel)(esp_lcd_panel_io_handle_t io,
                              int32_t rst_gpio,
                              esp_lcd_panel_handle_t *out_panel);
    esp_err_t (*get_orient_params)(af_orient_e orient,
                                   af_panel_orient_params_t *out_params);
    esp_err_t (*set_sleep)(esp_lcd_panel_handle_t panel, bool sleep);
} af_panel_ops_t;

const af_panel_ops_t *af_panel_st7789_get_ops(void);

#ifdef __cplusplus
}
#endif

#endif /* AF_PANEL_PRIV_H */
