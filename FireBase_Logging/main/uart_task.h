
#ifndef UART_TASK_H
#define UART_TASK_H

#include "esp_err.h"

/* Start UART telemetry and command reception tasks */
esp_err_t uart_task_start(void);

#endif
