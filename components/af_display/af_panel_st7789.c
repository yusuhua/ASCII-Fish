/**
 * @file af_panel_st7789.c
 * @brief Calibrated 1.3" 240x240 IPS `ST7789V` panel backend for `af_display`.
 *
 * Applies the low-voltage IPS register sequence (`VCOM=0x20`, `VRHS=0x0B`,
 * `Gamma 2.2`, `CACE=0x00`, `INVON=true`) for pure `#000000` prism black and
 * crisp neon saturation, plus exact `240x320` GRAM gap compensation.
 */

#include "af_panel_priv.h"

#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"

/* ========================================================================== */
/* Calibrated Register Sequence (12-Pin 1.3" IPS ST7789V)                     */
/* ========================================================================== */

static esp_err_t apply_golden_registers(esp_lcd_panel_io_handle_t io)
{
    static const uint8_t k_porch[]  = {0x0C, 0x0C, 0x00, 0x33, 0x33};
    static const uint8_t k_gate[]   = {0x35};
    static const uint8_t k_vcom[]   = {0x20};
    static const uint8_t k_lcm[]    = {0x2C};
    static const uint8_t k_vdv_en[] = {0x01};
    static const uint8_t k_vrhs[]   = {0x0B};
    static const uint8_t k_vdv[]    = {0x20};
    static const uint8_t k_fr[]     = {0x0F};
    static const uint8_t k_pw[]     = {0xA4, 0xA1};
    static const uint8_t k_pv_gam[] = {
        0xD0, 0x04, 0x0D, 0x11, 0x13, 0x2B, 0x3F,
        0x54, 0x4C, 0x18, 0x0D, 0x0B, 0x1F, 0x23
    };
    static const uint8_t k_nv_gam[] = {
        0xD0, 0x04, 0x0C, 0x11, 0x13, 0x2C, 0x3F,
        0x44, 0x51, 0x2F, 0x1F, 0x1F, 0x20, 0x23
    };
    static const uint8_t k_cace[]   = {0x00};

    typedef struct {
        uint8_t        cmd;
        const uint8_t *data;
        size_t         len;
    } reg_entry_t;

    const reg_entry_t table[] = {
        {0xB2U, k_porch,  sizeof(k_porch)},
        {0xB7U, k_gate,   sizeof(k_gate)},
        {0xBBU, k_vcom,   sizeof(k_vcom)},
        {0xC0U, k_lcm,    sizeof(k_lcm)},
        {0xC2U, k_vdv_en, sizeof(k_vdv_en)},
        {0xC3U, k_vrhs,   sizeof(k_vrhs)},
        {0xC4U, k_vdv,    sizeof(k_vdv)},
        {0xC6U, k_fr,     sizeof(k_fr)},
        {0xD0U, k_pw,     sizeof(k_pw)},
        {0xE0U, k_pv_gam, sizeof(k_pv_gam)},
        {0xE1U, k_nv_gam, sizeof(k_nv_gam)},
        {0x55U, k_cace,   sizeof(k_cace)},
    };

    for (size_t i = 0U; i < (sizeof(table) / sizeof(table[0])); i++) {
        const esp_err_t err = esp_lcd_panel_io_tx_param(io, (int)table[i].cmd,
                                                        table[i].data, table[i].len);
        if (err != ESP_OK) {
            return err;
        }
    }
    return ESP_OK;
}

/* ========================================================================== */
/* Panel Operations                                                           */
/* ========================================================================== */

static esp_err_t st7789_create_panel(esp_lcd_panel_io_handle_t io,
                                     int32_t rst_gpio,
                                     esp_lcd_panel_handle_t *out_panel)
{
    if ((io == NULL) || (out_panel == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    const esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = (int)rst_gpio,
        .rgb_ele_order  = LCD_RGB_ELEMENT_ORDER_RGB,
        .data_endian    = LCD_RGB_DATA_ENDIAN_BIG,
        .bits_per_pixel = 16U,
        .flags          = {.reset_active_high = 0U},
        .vendor_config  = NULL,
    };

    esp_lcd_panel_handle_t panel = NULL;
    esp_err_t err = esp_lcd_new_panel_st7789(io, &panel_cfg, &panel);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_lcd_panel_reset(panel);
    if (err == ESP_OK) {
        err = esp_lcd_panel_init(panel);
    }
    if (err == ESP_OK) {
        err = apply_golden_registers(io);
    }
    if (err == ESP_OK) {
        err = esp_lcd_panel_invert_color(panel, true);
    }
    if (err != ESP_OK) {
        (void)esp_lcd_panel_del(panel);
        return err;
    }

    *out_panel = panel;
    return ESP_OK;
}

static esp_err_t st7789_get_orient_params(af_orient_e orient,
                                          af_panel_orient_params_t *out_params)
{
    if (out_params == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    switch (orient) {
    case AF_ORIENT_ROT_180:
        *out_params = (af_panel_orient_params_t){true,  true,  false,  0, 80};
        return ESP_OK;
    case AF_ORIENT_PRISM_Y:
        *out_params = (af_panel_orient_params_t){false, true,  false,  0, 80};
        return ESP_OK;
    case AF_ORIENT_PRISM_X:
        *out_params = (af_panel_orient_params_t){true,  false, false,  0,  0};
        return ESP_OK;
    case AF_ORIENT_NORMAL:
        *out_params = (af_panel_orient_params_t){false, false, false,  0,  0};
        return ESP_OK;
    case AF_ORIENT_ROT_90:
        *out_params = (af_panel_orient_params_t){true,  false, true,   0,  0};
        return ESP_OK;
    case AF_ORIENT_ROT_270:
        *out_params = (af_panel_orient_params_t){false, true,  true,  80,  0};
        return ESP_OK;
    case AF_ORIENT_PRISM_90_Y:
        *out_params = (af_panel_orient_params_t){false, false, true,   0,  0};
        return ESP_OK;
    case AF_ORIENT_PRISM_90_X:
        *out_params = (af_panel_orient_params_t){true,  true,  true,  80,  0};
        return ESP_OK;
    default:
        return ESP_ERR_INVALID_ARG;
    }
}

static esp_err_t st7789_set_sleep(esp_lcd_panel_handle_t panel, bool sleep)
{
    if (panel == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (sleep) {
        esp_err_t err = esp_lcd_panel_disp_on_off(panel, false);
        if (err == ESP_OK) {
            err = esp_lcd_panel_disp_sleep(panel, true);
        }
        return err;
    }

    esp_err_t err = esp_lcd_panel_disp_sleep(panel, false);
    if (err == ESP_OK) {
        err = esp_lcd_panel_disp_on_off(panel, true);
    }
    return err;
}

static const af_panel_ops_t s_st7789_ops = {
    .name              = AF_BOARD_PANEL_NAME,
    .create_panel      = st7789_create_panel,
    .get_orient_params = st7789_get_orient_params,
    .set_sleep         = st7789_set_sleep,
};

const af_panel_ops_t *af_panel_st7789_get_ops(void)
{
    return &s_st7789_ops;
}
