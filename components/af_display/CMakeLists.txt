idf_component_register(
    SRCS
        "af_display.c"
        "af_panel_st7789.c"
    INCLUDE_DIRS
        "include"
    REQUIRES
        esp_common
    PRIV_REQUIRES
        driver
        esp_driver_gpio
        esp_lcd
        esp_timer
        freertos
        log
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall
    -Wextra
    -Werror
    -Wshadow
    -Wdouble-promotion
    -Wfloat-conversion
)
