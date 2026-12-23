
#ifndef SENSOR_TASK_H
#define SENSOR_TASK_H

#include "esp_err.h"

/* Create and start the periodic sensor sampling task */
esp_err_t sensor_task_start(void);

#endif
