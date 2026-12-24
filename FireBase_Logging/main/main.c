
#include "esp_log.h"
#include " wifi_manager.h"
#include "bme680.h"
#include "telemetry.h"
#include "sensor_task.h"
#include "uart_task.h"
#include "command_handler.h"

static const char *TAG = "MAIN";


void app_main(void)
{
    esp_err_t result;

    /* 1. Initialize I2C */
    result = bme680_init();

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "I2C initialization failed: %s",
                 esp_err_to_name(result));
        return;
    }

    /* 2. Detect the physical BME680 */
    result = bme680_detect();

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "BME680 detection failed");
        return;
    }

    /* 3. Load factory calibration coefficients */
    result = bme680_read_calibration_data();

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Calibration loading failed");
        return;
    }

    /* 4. Initialize independent telemetry queues */
    result = telemetry_init();

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Telemetry initialization failed");
        return;
    }

    /* 5. Initialize command queue */
    result = command_handler_init();

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Command handler initialization failed");
        return;
    }

    /* 6. Start sensor sampling task */
    result = sensor_task_start();

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Sensor task startup failed");
        return;
    }

    /* 7. Start UART transmission and reception tasks */
    result = uart_task_start();

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "UART task startup failed");
        return;
    }
    /* Initialize Wi-Fi without blocking sensor and UART operation. */
result = wifi_manager_init();

if (result != ESP_OK)
{
    ESP_LOGE(TAG, "Wi-Fi initialization failed: %s",
             esp_err_to_name(result));

    /* Continue running sensor and UART functionality. */
}
    /* 8. Start command execution task */
    result = command_execution_start();

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Command execution startup failed");
        return;
    }

    ESP_LOGI(TAG, "Sensor hub initialization completed");
}
