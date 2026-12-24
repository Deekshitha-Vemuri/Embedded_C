
#include <stdint.h>
#include <stdbool.h>

#include "sensor_task.h"
#include "bme680.h"
#include "telemetry.h"
#include "config.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_err.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#define SENSOR_TASK_STACK_SIZE 4096
#define SENSOR_TASK_PRIORITY   5

#define SENSOR_ENABLED_BIT (1U << 0)

static EventGroupHandle_t sensor_event_group = NULL;

static const char *TAG = "SENSOR_TASK";


/* Periodically acquires sensor data and publishes telemetry. */
static void sensor_sampling_task(void *pvParameters)
{
    (void)pvParameters;

    uint32_t sequence_number = 0;

    TickType_t last_wake_time = xTaskGetTickCount();

    const TickType_t sample_period =
        pdMS_TO_TICKS(SENSOR_SAMPLE_INTERVAL_MS);

    telemetry_data_t telemetry;

    ESP_LOGI(TAG, "Sensor sampling task started");

    while (1)
    {
        /* Wait until sensor sampling is enabled. */
        xEventGroupWaitBits(
            sensor_event_group,
            SENSOR_ENABLED_BIT,
            pdFALSE,
            pdTRUE,
            portMAX_DELAY
        );

        /* Reset periodic schedule after a pause. */
        last_wake_time = xTaskGetTickCount();

        /* Acquire one compensated sensor measurement. */
        bme680_sensor_data_t sensor_data;

        esp_err_t result = bme680_read_sensor(&sensor_data);

        if (result == ESP_OK)
        {
            sequence_number++;

            /* Build the shared telemetry record. */
            telemetry.sequence_number = sequence_number;

            telemetry.captured_at_us =
                (uint64_t)esp_timer_get_time();

            telemetry.temperature_centi_c =
                sensor_data.temperature_centi_c;

            telemetry.pressure_pa =
                sensor_data.pressure_pa;

            telemetry.humidity_milli_percent =
                sensor_data.humidity_milli_percent;

            /* Publish independent copies to both queues. */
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

        /* Maintain periodic sampling. */
        vTaskDelayUntil(&last_wake_time, sample_period);
    }
}


/* Creates and starts the sensor sampling task. */
esp_err_t sensor_task_start(void)
{
    sensor_event_group = xEventGroupCreate();

    if (sensor_event_group == NULL)
    {
        ESP_LOGE(TAG, "Failed to create sensor event group");
        return ESP_ERR_NO_MEM;
    }

    /* Enable sensor sampling initially. */
    xEventGroupSetBits(sensor_event_group, SENSOR_ENABLED_BIT);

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
        ESP_LOGE(TAG, "Failed to create sensor task");

        vEventGroupDelete(sensor_event_group);
        sensor_event_group = NULL;

        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Sensor sampling task started");

    return ESP_OK;
}


/* Enables or pauses sensor sampling. */
esp_err_t sensor_task_set_enabled(bool enabled)
{
    if (sensor_event_group == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (enabled)
    {
        xEventGroupSetBits(sensor_event_group, SENSOR_ENABLED_BIT);
    }
    else
    {
        xEventGroupClearBits(sensor_event_group, SENSOR_ENABLED_BIT);
    }

    return ESP_OK;
}


/* Returns the current sensor sampling state. */
bool sensor_task_is_enabled(void)
{
    if (sensor_event_group == NULL)
    {
        return false;
    }

    EventBits_t bits = xEventGroupGetBits(sensor_event_group);

    return (bits & SENSOR_ENABLED_BIT) != 0;
}
