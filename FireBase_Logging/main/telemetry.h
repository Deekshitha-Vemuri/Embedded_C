
#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

/* One complete sensor measurement */
typedef struct
{
    uint32_t sequence_number;
    uint64_t captured_at_us;

    int16_t temperature_centi_c;
    uint32_t pressure_pa;
    uint32_t humidity_milli_percent;

} telemetry_data_t;

/* Independent queues for each consumer */
extern QueueHandle_t g_uart_telemetry_queue;
extern QueueHandle_t g_firebase_telemetry_queue;

/* Initialize both telemetry queues */
esp_err_t telemetry_init(void);

/* Send a copy of a measurement to both queues */
esp_err_t telemetry_publish(const telemetry_data_t *data);

#endif
