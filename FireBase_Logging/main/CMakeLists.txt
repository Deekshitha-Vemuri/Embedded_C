
idf_component_register(
    SRCS
        "main.c"
        "bme680.c"
        "bme680_compensation.c"
        "telemetry.c"
        "sensor_task.c"
        "uart_task.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_driver_i2c
        esp_driver_uart
        esp_timer
)
