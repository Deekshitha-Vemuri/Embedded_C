
#ifndef COMMAND_HANDLER_H
#define COMMAND_HANDLER_H

#include "esp_err.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

typedef enum
{
    COMMAND_READ_SENSOR,
    COMMAND_STOP_SENSOR,
    COMMAND_STATUS,
    COMMAND_WIFI_OFF,
    COMMAND_WIFI_ON

} device_command_t;

extern QueueHandle_t g_command_queue;

esp_err_t command_handler_init(void);

esp_err_t command_parse(
    const char *command_text,
    device_command_t *command
);

esp_err_t command_execution_start(void);

#endif
