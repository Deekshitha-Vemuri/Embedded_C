
#include "esp_log.h"
#include "bme680.h"
#include "telemetry.h"
#include "sensor_task.h"
#include "uart_task.h"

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

    /* 5. Start periodic sensor sampling */
    result = sensor_task_start();

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Sensor task startup failed");
        return;
    }

    ESP_LOGI(TAG, "Sensor hub initialization completed");
    /* Initialize I2C and BME680 */
/* Detect sensor */
/* Load calibration data */

/* Initialize telemetry queues */
result = telemetry_init();

if (result != ESP_OK)
{
    return;
}

/* Initialize UART */
result = uart_comm_init();

if (result != ESP_OK)
{
    return;
}

/* Start UART consumer */
result = uart_task_start();

if (result != ESP_OK)
{
    return;
}

/* Start sensor producer */
result = sensor_task_start();

if (result != ESP_OK)
{
    return;
}
}
