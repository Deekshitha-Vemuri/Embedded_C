
#include <stdio.h>

#include "uart_task.h"
#include "telemetry.h"
#include "command_handler.h"
#include <stdbool.h>
#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "UART_TASK";
/* ADD THESE */
static TaskHandle_t uart_tx_task_handle = NULL;
static TaskHandle_t uart_rx_task_handle = NULL;
#define UART_TASK_STACK_SIZE  4096
#define UART_TASK_PRIORITY    5
#define COMMAND_BUFFER_SIZE   64


/* ============================================================
   1. TRANSMIT SENSOR TELEMETRY
   ============================================================ */

static void uart_send_telemetry(const telemetry_data_t *data)
{
    ESP_LOGI(TAG,
             "DATA,%lu,%llu,%d,%lu,%lu",
             (unsigned long)data->sequence_number,
             (unsigned long long)data->captured_at_us,
             (int)data->temperature_centi_c,
             (unsigned long)data->pressure_pa,
             (unsigned long)data->humidity_milli_percent);
}


/* Consume telemetry records from the UART queue */
static void uart_communication_task(void *pvParameters)
{
	 (void)pvParameters;
    telemetry_data_t data;

    ESP_LOGI(TAG, "UART telemetry consumer started");

    while (1)
    {
        if (xQueueReceive(
                g_uart_telemetry_queue,
                &data,
                portMAX_DELAY) == pdPASS)
        {
            uart_send_telemetry(&data);
        }
    }
}


/* ============================================================
   2. PROCESS RECEIVED COMMANDS
   ============================================================ */

static void uart_process_command(const char *text)
{
    device_command_t command;

    esp_err_t result = command_parse(text, &command);

    if (result != ESP_OK)
    {
        ESP_LOGW(TAG, "RESPONSE,ERROR,UNKNOWN_COMMAND");
        return;
    }

    if (xQueueSend(g_command_queue, &command, 0) != pdPASS)
    {
        ESP_LOGW(TAG, "RESPONSE,ERROR,COMMAND_QUEUE_FULL");
        return;
    }

    ESP_LOGI(TAG, "RESPONSE,ACCEPTED,%s", text);
}


/* ============================================================
   3. RECEIVE COMMANDS FROM PC
   ============================================================ */

static void uart_command_task(void *pvParameters)
{
	  (void)pvParameters;
    char command_buffer[COMMAND_BUFFER_SIZE];

    size_t index = 0;
    bool buffer_overflow = false;

    ESP_LOGI(TAG, "UART command receiver started");

    while (1)
    {
        int received_char = getchar();

        if (received_char == EOF)
        {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        char ch = (char)received_char;

        /* Ignore carriage return */
        if (ch == '\r')
        {
            continue;
        }

        /* Newline indicates a complete command */
        if (ch == '\n')
        {
            if (!buffer_overflow && index > 0)
            {
                command_buffer[index] = '\0';

                uart_process_command(command_buffer);
            }
            else if (buffer_overflow)
            {
                ESP_LOGW(TAG,
                         "RESPONSE,ERROR,COMMAND_TOO_LONG");
            }

            /* Reset buffer for the next command */
            index = 0;
            buffer_overflow = false;

            continue;
        }

        /* Ignore remaining characters of an oversized command */
        if (buffer_overflow)
        {
            continue;
        }

        /* Prevent buffer overflow */
        if (index < COMMAND_BUFFER_SIZE - 1)
        {
            command_buffer[index++] = ch;
        }
        else
        {
            buffer_overflow = true;
        }
    }
}


/* ============================================================
   4. START UART COMMUNICATION TASKS
   ============================================================ */


esp_err_t uart_task_start(void)
{
    if (g_uart_telemetry_queue == NULL ||
        g_command_queue == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }

    /* Prevent duplicate task creation. */
    if (uart_tx_task_handle != NULL ||
        uart_rx_task_handle != NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }

    /* Create telemetry transmission task. */
    BaseType_t tx_result = xTaskCreate(
        uart_communication_task,
        "uart_tx",
        UART_TASK_STACK_SIZE,
        NULL,
        UART_TASK_PRIORITY,
        &uart_tx_task_handle
    );

    if (tx_result != pdPASS)
    {
        uart_tx_task_handle = NULL;
        ESP_LOGE(TAG, "Failed to create UART TX task");
        return ESP_ERR_NO_MEM;
    }

    /* Create command reception task. */
    BaseType_t rx_result = xTaskCreate(
        uart_command_task,
        "uart_rx",
        UART_TASK_STACK_SIZE,
        NULL,
        UART_TASK_PRIORITY,
        &uart_rx_task_handle
    );

    if (rx_result != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create UART RX task");

        /* Clean up the already-created TX task. */
        vTaskDelete(uart_tx_task_handle);
        uart_tx_task_handle = NULL;
        uart_rx_task_handle = NULL;

        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "UART communication tasks started");

    return ESP_OK;
}
