
#include <stdio.h>
#include <string.h>

#include "uart_task.h"
#include "telemetry.h"
#include "config.h"

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "UART_TASK";

/* Initialize UART0 */
esp_err_t uart_comm_init(void)
{
    uart_config_t uart_config = {
        .baud_rate = UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT
    };

    esp_err_t result = uart_driver_install(
        UART_PORT,
        UART_RX_BUFFER_SIZE,
        UART_TX_BUFFER_SIZE,
        0,
        NULL,
        0
    );

    if (result != ESP_OK)
    {
        return result;
    }

    result = uart_param_config(UART_PORT, &uart_config);

    if (result != ESP_OK)
    {
        uart_driver_delete(UART_PORT);
        return result;
    }

    result = uart_set_pin(
        UART_PORT,
        UART_TX_GPIO,
        UART_RX_GPIO,
        UART_PIN_NO_CHANGE,
        UART_PIN_NO_CHANGE
    );

    if (result != ESP_OK)
    {
        uart_driver_delete(UART_PORT);
        return result;
    }

    return ESP_OK;
}


/* Convert telemetry into a CSV record and transmit it */
static esp_err_t uart_send_telemetry(
    const telemetry_data_t *data)
{
    char message[128];

    int length = snprintf(
        message,
        sizeof(message),
        "DATA,%lu,%llu,%d,%lu,%lu\n",
        (unsigned long)data->sequence_number,
        (unsigned long long)data->captured_at_us,
        (int)data->temperature_centi_c,
        (unsigned long)data->pressure_pa,
        (unsigned long)data->humidity_milli_percent
    );

    if (length < 0 || length >= sizeof(message))
    {
        return ESP_ERR_INVALID_SIZE;
    }

    int bytes_written = uart_write_bytes(
        UART_PORT,
        message,
        length
    );

    if (bytes_written != length)
    {
        return ESP_FAIL;
    }

    return ESP_OK;
}


/* Consume telemetry records from the UART queue */
static void uart_communication_task(void *pvParameters)
{
    telemetry_data_t data;

    while (1)
    {
        if (xQueueReceive(
                g_uart_telemetry_queue,
                &data,
                portMAX_DELAY) == pdPASS)
        {
            esp_err_t result = uart_send_telemetry(&data);

            if (result != ESP_OK)
            {
                /* Transmission failure will be handled
                   by our diagnostics stage. */
            }
        }
    }
}


/* Create the UART consumer task */
esp_err_t uart_task_start(void)
{
    if (g_uart_telemetry_queue == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }

    BaseType_t result = xTaskCreate(
        uart_communication_task,
        "uart_task",
        UART_TASK_STACK_SIZE,
        NULL,
        UART_TASK_PRIORITY,
        NULL
    );

    return (result == pdPASS) ? ESP_OK : ESP_ERR_NO_MEM;
}
