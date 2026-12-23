
#include "telemetry.h"
#include "config.h"
#include "esp_log.h"

static const char *TAG = "TELEMETRY";

/* Queue handles */
QueueHandle_t g_uart_telemetry_queue = NULL;
QueueHandle_t g_firebase_telemetry_queue = NULL;


/* Create both independent queues */
esp_err_t telemetry_init(void)
{
    if (g_uart_telemetry_queue != NULL ||
        g_firebase_telemetry_queue != NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }

    g_uart_telemetry_queue =
        xQueueCreate(UART_TELEMETRY_QUEUE_LENGTH,
                     sizeof(telemetry_data_t));

    if (g_uart_telemetry_queue == NULL)
    {
        ESP_LOGE(TAG, "UART queue creation failed");
        return ESP_ERR_NO_MEM;
    }

    g_firebase_telemetry_queue =
        xQueueCreate(FIREBASE_TELEMETRY_QUEUE_LENGTH,
                     sizeof(telemetry_data_t));

    if (g_firebase_telemetry_queue == NULL)
    {
        ESP_LOGE(TAG, "Firebase queue creation failed");

        vQueueDelete(g_uart_telemetry_queue);
        g_uart_telemetry_queue = NULL;

        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "UART telemetry queue created");
    ESP_LOGI(TAG, "Firebase telemetry queue created");

    return ESP_OK;
}


/* Publish one measurement to both queues */
esp_err_t telemetry_publish(const telemetry_data_t *data)
{
    if (data == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    if (g_uart_telemetry_queue == NULL ||
        g_firebase_telemetry_queue == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }

    /* Send independently without blocking the sensor task */
    BaseType_t uart_result =
        xQueueSend(g_uart_telemetry_queue, data, 0);

    BaseType_t firebase_result =
        xQueueSend(g_firebase_telemetry_queue, data, 0);

    if (uart_result != pdPASS)
    {
        ESP_LOGW(TAG, "UART queue full: measurement %lu dropped",
                 (unsigned long)data->sequence_number);
    }

    if (firebase_result != pdPASS)
    {
        ESP_LOGW(TAG, "Firebase queue full: measurement %lu dropped",
                 (unsigned long)data->sequence_number);
    }

    if (uart_result != pdPASS || firebase_result != pdPASS)
    {
        return ESP_FAIL;
    }

    return ESP_OK;
}
