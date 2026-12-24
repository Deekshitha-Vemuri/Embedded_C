idf_component_register(
    SRCS
        "main.c"
        "bme680.c"
        "bme680_compensation.c"
        "telemetry.c"
        "sensor_task.c"
        "uart_task.c"
        "command_handler.c"
        "wifi_manager.c"

    INCLUDE_DIRS "."

    REQUIRES
        esp_driver_i2c
        esp_timer
        esp_wifi
        esp_event
        esp_netif
        nvs_flash
        esp_http_client
mbedtls
json
)