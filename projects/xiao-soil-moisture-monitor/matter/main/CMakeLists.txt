idf_component_register(
    SRC_DIRS "."
    PRIV_INCLUDE_DIRS "." "${ESP_MATTER_PATH}/examples/common/utils"
    REQUIRES
        esp_matter
        esp_adc
        esp_driver_gpio
        esp_driver_ledc
        driver
        nvs_flash
        esp_timer
        esp_pm
        openthread
)

target_compile_options(${COMPONENT_LIB} PRIVATE "-DCHIP_HAVE_CONFIG_H")
