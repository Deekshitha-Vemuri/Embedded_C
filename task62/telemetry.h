#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stddef.h>

#include "sensor.h"

/* Maximum space reserved for one encoded telemetry message. */
#define TELEMETRY_BUFFER_SIZE 160

/* Converts a sensor sample into a newline-delimited message. */
int telemetry_encode(
    const SensorSample *sample,
    char *buffer,
    size_t buffer_size,
    size_t *encoded_length
);

#endif