
#ifndef SENSOR_TASK_H
#define SENSOR_TASK_H

#include <stdbool.h>
#include "esp_err.h"

/* Create and start the periodic sensor sampling task */
esp_err_t sensor_task_start(void);

/* Enable or disable periodic sensor sampling */
esp_err_t sensor_task_set_enabled(bool enabled);

/* Check whether periodic sampling is enabled */
bool sensor_task_is_enabled(void);

#endif
