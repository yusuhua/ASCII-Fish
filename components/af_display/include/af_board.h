/**
 * @file af_board.h
 * @brief Hardware pinout, display geometry, and prism orientation constants for ascii-fish.
 *
 * Verified against ESP32-C3 SuperMini + 1.3" 240x240 IPS (`ST7789V`) mounted inside
 * a 45-degree optical beam-splitter prism cube (`AF_ORIENT_ROT_90` default).
 */

#ifndef AF_BOARD_H
#define AF_BOARD_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ========================================================================== */
/* Optical Prism Display Orientation Presets                                  */
/* ========================================================================== */

/**
 * @brief Display orientation presets compensating enclosure mounting and prism mirror.
 *
 * Covers all 8 orthogonal orientations (`MV=0` 0/180 deg and `MV=1` 90/270 deg)
 * with exact `ST7789V` `240x320` internal GRAM gap compensation (`MY=1 -> gap=80`).
 */
typedef enum {
    AF_ORIENT_ROT_180    = 0,  ///< 180-deg inverted mount (MX=1, MY=1, MV=0, gap=0,80)
    AF_ORIENT_PRISM_Y    = 1,  ///< Vertical prism mirror (MX=0, MY=1, MV=0, gap=0,80)
    AF_ORIENT_PRISM_X    = 2,  ///< Horizontal mirror (MX=1, MY=0, MV=0, gap=0,0)
    AF_ORIENT_NORMAL     = 3,  ///< Direct view without flip (MX=0, MY=0, MV=0, gap=0,0)
    AF_ORIENT_ROT_90     = 4,  ///< Default 90-deg CW mount (MX=1, MY=0, MV=1, gap=0,0)
    AF_ORIENT_ROT_270    = 5,  ///< 270-deg CW mount (MX=0, MY=1, MV=1, gap=80,0)
    AF_ORIENT_PRISM_90_Y = 6,  ///< 90-deg CW + vertical mirror (MX=0, MY=0, MV=1, gap=0,0)
    AF_ORIENT_PRISM_90_X = 7,  ///< 90-deg CW + horizontal mirror (MX=1, MY=1, MV=1, gap=80,0)
    AF_ORIENT_COUNT      = 8   ///< Total number of valid orientation presets
} af_orient_e;

#ifndef AF_ORIENT_DEFAULT
#define AF_ORIENT_DEFAULT           AF_ORIENT_ROT_90    ///< Default 90-deg CW prism orientation
#endif

/* ========================================================================== */
/* Verified ESP32-C3 SuperMini + ST7789V 1.3" 240x240 Pinout & Geometry       */
/* ========================================================================== */

#define AF_BOARD_PANEL_NAME         "ST7789V 1.3in 240x240" ///< Human-readable panel name
#define AF_BOARD_PIN_LCD_SCLK       6                       ///< SPI2 SCLK GPIO
#define AF_BOARD_PIN_LCD_MOSI       7                       ///< SPI2 MOSI GPIO
#define AF_BOARD_PIN_LCD_CS         10                      ///< SPI2 CS GPIO
#define AF_BOARD_PIN_LCD_DC         4                       ///< LCD Data/Command GPIO
#define AF_BOARD_PIN_LCD_RST        3                       ///< LCD Reset GPIO (active-low)
#define AF_BOARD_PIN_LCD_BL         (-1)                    ///< Backlight GPIO (-1 = always-on)
#define AF_BOARD_LCD_SPI_HZ         40000000U               ///< Nominal SPI pixel clock (40 MHz)

#define AF_BOARD_LCD_W_PX           240U                    ///< Display width (px)
#define AF_BOARD_LCD_H_PX           240U                    ///< Display height (px)
#define AF_BOARD_LCD_PHYS_W_UM      23400U                  ///< Physical active width (um)
#define AF_BOARD_LCD_PHYS_H_UM      23400U                  ///< Physical active height (um)
#define AF_BOARD_LCD_STRIP_H_PX     16U                     ///< Horizontal DMA strip height (px)
#define AF_BOARD_LCD_MAX_STRIP_PX   3840U                   ///< Pixels per DMA strip buffer (240*16)

#ifdef __cplusplus
}
#endif

#endif /* AF_BOARD_H */
