#include "logger.h"
#include <inttypes.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>

/* Opens the log file in append mode and initializes synchronization. */
int logger_init(HubLogger *logger, const char *filename)
{
    FILE *file;

    if (logger == NULL ||
        filename == NULL ||
        *filename == '\0' ||
        logger->initialized)
    {
        return 0;
    }

    /* Open in append mode to preserve previous log records. */
    file = fopen(filename, "a");

    if (file == NULL)
    {
        perror("Unable to open log file");
        return 0;
    }

    /* Initialize the lock used by all logging threads. */
    if (!InitializeCriticalSectionEx(&logger->lock, 0, 0))
    {
        fclose(file);
        return 0;
    }

    logger->file = file;
    logger->initialized = 1;

    return 1;
}

/* Writes one timestamped entry safely. */
int logger_write(
    HubLogger *logger,
    const char *level,
    const char *format,
    ...)
{
    struct timespec now;
    uint64_t timestamp_ms;

    va_list args;
    int success = 1;

    if (logger == NULL ||
        level == NULL ||
        format == NULL ||
        !logger->initialized ||
        logger->file == NULL)
    {
        return 0;
    }

    /* Obtain the current UTC timestamp. */
    if (timespec_get(&now, TIME_UTC) != TIME_UTC)
    {
        return 0;
    }

    timestamp_ms =
        ((uint64_t)now.tv_sec * UINT64_C(1000)) +
        ((uint64_t)now.tv_nsec / UINT64_C(1000000));

    /* Protect the complete file-writing operation. */
    EnterCriticalSection(&logger->lock);

    /* Write the timestamp and event level. */
    if (fprintf(
            logger->file,
            "[timestamp_ms=%" PRIu64 "] [%s] ",
            timestamp_ms,
            level) < 0)
    {
        success = 0;
    }

    /* Write the event-specific information. */
    va_start(args, format);

    if (vfprintf(logger->file, format, args) < 0)
    {
        success = 0;
    }

    va_end(args);

    /* Terminate the log entry and flush buffered data. */
    if (fputc('\n', logger->file) == EOF)
    {
        success = 0;
    }

    if (fflush(logger->file) == EOF)
    {
        success = 0;
    }

    LeaveCriticalSection(&logger->lock);

    return success;
}

/* Saves a sensor reading and its alarm condition. */
int logger_log_sample(
    HubLogger *logger,
    const SensorSample *sample)
{
    const char *level;
    const char *status;

    if (sample == NULL ||
        !isfinite(sample->temperature_c) ||
        !isfinite(sample->battery_percent))
    {
        return 0;
    }

    level = sample->alarm_active ? "ALARM" : "INFO";

    status = sample->alarm_active ? "ALARM" : "NORMAL";

    return logger_write(
        logger,
        level,
        "seq=%" PRIu64
        " sample_timestamp_ms=%" PRIu64
        " temp=%.1f"
        " battery=%.1f"
        " status=%s",
        sample->sequence_number,
        sample->timestamp_ms,
        (double)sample->temperature_c,
        (double)sample->battery_percent,
        status
    );
}

/* Flushes, closes the file and releases synchronization resources. */
int logger_destroy(HubLogger *logger)
{
    int success = 1;

    if (logger == NULL)
    {
        return 0;
    }

    if (!logger->initialized)
    {
        return 1;
    }

    /*
     * The caller must stop and join all logging threads before
     * destroying the logger.
     */
    EnterCriticalSection(&logger->lock);

    if (fflush(logger->file) == EOF)
    {
        success = 0;
    }

    if (fclose(logger->file) != 0)
    {
        success = 0;
    }

    logger->file = NULL;

    LeaveCriticalSection(&logger->lock);

    DeleteCriticalSection(&logger->lock);

    logger->initialized = 0;

    return success;
}
