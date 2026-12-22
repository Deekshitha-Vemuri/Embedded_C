
#ifndef LOGGER_H
#define LOGGER_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

#include "sensor.h"

#include <stdio.h>

/* Stores the log file and synchronization resource. */
typedef struct
{
    FILE *file;

    CRITICAL_SECTION lock;

    int initialized;

} HubLogger;

/* Opens the log file and initializes its lock. */
int logger_init(HubLogger *logger, const char *filename);

/* Writes a timestamped application event. */
int logger_write(
    HubLogger *logger,
    const char *level,
    const char *format,
    ...
);

/* Writes a sensor reading with its alarm status. */
int logger_log_sample(
    HubLogger *logger,
    const SensorSample *sample
);

/* Flushes and closes the file after all logging threads stop. */
int logger_destroy(HubLogger *logger);

#endif
