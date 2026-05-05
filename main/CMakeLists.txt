idf_component_register(
    SRCS
        "main.c"
        "buck_pwm.c"
        "buck_adc.c"
    INCLUDE_DIRS "."
    REQUIRES
        driver
        esp_driver_mcpwm
        esp_adc
)
