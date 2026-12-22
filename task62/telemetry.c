
#include "telemetry.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>

/* Checks whether the sensor sample contains valid values. */
static int telemetry_sample_is_valid(const SensorSample *sample)
{
    if (sample == NULL)
    {
        return 0;
    }

    /* Sequence numbers begin at 1. */
    if (sample->sequence_number == 0)
    {
        return 0;
    }

    /* Reject invalid floating-point readings. */
    if (!isfinite(sample->temperature_c) ||
        !isfinite(sample->battery_percent))
    {
        return 0;
    }

    /* Battery percentage must be between 0 and 100. */
    if (sample->battery_percent < 0.0f ||
        sample->battery_percent > 100.0f)
    {
        return 0;
    }

    return 1;
}

/* Converts a sensor sample into a telemetry message. */
int telemetry_encode(
    const SensorSample *sample,
    char *buffer,
    size_t buffer_size,
    size_t *encoded_length)
{
    int written;
    const char *alarm_status;

    if (buffer == NULL || buffer_size == 0 ||
        encoded_length == NULL)
    {
        return 0;
    }

    *encoded_length = 0;
    buffer[0] = '\0';

    /* Validate the sample before encoding it. */
    if (!telemetry_sample_is_valid(sample))
    {
        return 0;
    }

    /* Determine the alarm status text. */
    alarm_status = sample->alarm_active ? "ALARM" : "NORMAL";

    /* Format all sample fields into one message. */
    written = snprintf(
        buffer,
        buffer_size,
        "seq=%" PRIu64
        " temp=%.1f"
        " battery=%.1f"
        " timestamp_ms=%" PRIu64
        " %s\n",
        sample->sequence_number,
        (double)sample->temperature_c,
        (double)sample->battery_percent,
        sample->timestamp_ms,
        alarm_status
    );

    /* Reject formatting errors or truncated messages. */
    if (written < 0 || (size_t)written >= buffer_size)
    {
        buffer[0] = '\0';
        return 0;
    }

    /* Return the number of encoded bytes, excluding '\0'. */
    *encoded_length = (size_t)written;

    return 1;
}
