
#include <string.h>
#include " wifi_manager.h"
#include "command_handler.h"
#include "config.h"
#include "esp_log.h"

static const char *TAG = "COMMAND";

QueueHandle_t g_command_queue = NULL;
static TaskHandle_t command_task_handle = NULL;

#include "sensor_task.h"
#include "freertos/task.h"

#define COMMAND_TASK_STACK_SIZE 4096
#define COMMAND_TASK_PRIORITY   5

/* Create the command queue */
esp_err_t command_handler_init(void)
{
    if (g_command_queue != NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }

    g_command_queue = xQueueCreate(
        5,
        sizeof(device_command_t)
    );

    if (g_command_queue == NULL)
    {
        ESP_LOGE(TAG, "Command queue creation failed");
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Command queue initialized");

    return ESP_OK;
}


/* Identify a command received from the PC */
esp_err_t command_parse(
    const char *command_text,
    device_command_t *command)
{
    if (command_text == NULL || command == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    if (strcmp(command_text, "READ_SENSOR") == 0)
    {
        *command = COMMAND_READ_SENSOR;
    }
    else if (strcmp(command_text, "STOP_SENSOR") == 0)
    {
        *command = COMMAND_STOP_SENSOR;
    }
    else if (strcmp(command_text, "STATUS") == 0)
    {
        *command = COMMAND_STATUS;
    }
    else if (strcmp(command_text, "WIFI_OFF") == 0)
    {
        *command = COMMAND_WIFI_OFF;
    }
    else if (strcmp(command_text, "WIFI_ON") == 0)
    {
        *command = COMMAND_WIFI_ON;
    }
    else
    {
        ESP_LOGW(TAG, "Unknown command: %s", command_text);
        return ESP_ERR_NOT_FOUND;
    }

    return ESP_OK;
}

/* Execute commands received through the command queue */
static void command_execution_task(void *pvParameters)
{
    device_command_t command;

    ESP_LOGI(TAG, "Command execution task started");

    while (1)
    {
        if (xQueueReceive(
                g_command_queue,
                &command,
                portMAX_DELAY) == pdPASS)
        {
            switch (command)
            {
                case COMMAND_READ_SENSOR:

                    if (sensor_task_set_enabled(true) == ESP_OK)
                    {
                        ESP_LOGI(TAG, "RESPONSE,SUCCESS,SENSOR_RUNNING");
                    }
                    else
                    {
                        ESP_LOGE(TAG, "RESPONSE,ERROR,SENSOR_CONTROL_FAILED");
                    }

                    break;


                case COMMAND_STOP_SENSOR:

                    if (sensor_task_set_enabled(false) == ESP_OK)
                    {
                        ESP_LOGI(TAG, "RESPONSE,SUCCESS,SENSOR_STOPPED");
                    }
                    else
                    {
                        ESP_LOGE(TAG, "RESPONSE,ERROR,SENSOR_CONTROL_FAILED");
                    }

                    break;


                case COMMAND_STATUS:

                    ESP_LOGI(TAG,
                             "RESPONSE,STATUS,SENSOR=%s",
                             sensor_task_is_enabled()
                                 ? "RUNNING"
                                 : "STOPPED");

                    break;


                case COMMAND_WIFI_OFF:
{
    esp_err_t result = wifi_manager_set_enabled(false);

    if (result == ESP_OK)
    {
        ESP_LOGI(TAG, "RESPONSE,SUCCESS,WIFI_DISABLED");
    }
    else
    {
        ESP_LOGE(TAG, "RESPONSE,ERROR,WIFI_OFF_FAILED");
    }

    break;
}


case COMMAND_WIFI_ON:
{
    esp_err_t result = wifi_manager_set_enabled(true);

    if (result == ESP_OK)
    {
        ESP_LOGI(TAG, "RESPONSE,SUCCESS,WIFI_STARTING");
    }
    else
    {
        ESP_LOGE(TAG, "RESPONSE,ERROR,WIFI_ON_FAILED");
    }

    break;
}


                default:

                    ESP_LOGW(TAG, "RESPONSE,ERROR,INVALID_COMMAND");

                    break;
            }
        }
    }
}


/* Create the command execution task */
esp_err_t command_execution_start(void)
{
    if (g_command_queue == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (command_task_handle != NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }

    BaseType_t result = xTaskCreate(
        command_execution_task,
        "command_executor",
        COMMAND_TASK_STACK_SIZE,
        NULL,
        COMMAND_TASK_PRIORITY,
        &command_task_handle
    );

    if (result != pdPASS)
    {
        command_task_handle = NULL;
        ESP_LOGE(TAG, "Failed to create command execution task");
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Command execution task started");

    return ESP_OK;
}