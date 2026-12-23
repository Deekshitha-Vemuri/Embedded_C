
#include <stdint.h>

#include "sensor_task.h"
#include "bme680.h"
#include "telemetry.h"
#include "config.h"

#include "esp_log.h"
#include "esp_timer.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "SENSOR_TASK";

#define SENSOR_TASK_STACK_SIZE 4096
#define SENSOR_TASK_PRIORITY   5

static void sensor_sampling_task(void *pvParameters)
{
    uint32_t sequence_number = 0;

    TickType_t last_wake_time = xTaskGetTickCount();

    const TickType_t sample_period =
        pdMS_TO_TICKS(SENSOR_SAMPLE_INTERVAL_MS);

    telemetry_data_t telemetry;

    ESP_LOGI(TAG, "Sensor sampling task started");

    while (1)
    {
        /* Acquire one compensated sensor measurement */
        bme680_sensor_data_t sensor_data;

        esp_err_t result = bme680_read_sensor(&sensor_data);

        if (result == ESP_OK)
        {
            sequence_number++;

            /* Build the shared telemetry record */
            telemetry.sequence_number = sequence_number;

            telemetry.captured_at_us =
                (uint64_t)esp_timer_get_time();

            telemetry.temperature_centi_c =
                sensor_data.temperature_centi_c;

            telemetry.pressure_pa =
                sensor_data.pressure_pa;

            telemetry.humidity_milli_percent =
                sensor_data.humidity_milli_percent;

            /* Publish independent copies to both queues */
            result = telemetry_publish(&telemetry);

            if (result != ESP_OK)
            {
                ESP_LOGW(TAG,
                         "Measurement %lu was not delivered to both queues",
                         (unsigned long)sequence_number);
            }
        }
        else
        {
            ESP_LOGE(TAG,
                     "Sensor measurement failed: %s",
                     esp_err_to_name(result));
        }

        /* Maintain a periodic sampling schedule */
        vTaskDelayUntil(&last_wake_time, sample_period);
    }
}

esp_err_t sensor_task_start(void)
{
    BaseType_t result = xTaskCreate(
        sensor_sampling_task,
        "sensor_sampling",
        SENSOR_TASK_STACK_SIZE,
        NULL,
        SENSOR_TASK_PRIORITY,
        NULL
    );

    if (result != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create sensor sampling task");
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}
