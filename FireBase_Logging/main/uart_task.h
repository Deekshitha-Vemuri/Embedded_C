
#ifndef UART_TASK_H
#define UART_TASK_H

#include "esp_err.h"

/* Initialize UART hardware */
esp_err_t uart_comm_init(void);

/* Start the UART communication task */
esp_err_t uart_task_start(void);

#endif
