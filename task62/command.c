
#include "command.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static CommandResult command_parse_line(const char *line)
{
    char normalized[COMMAND_LINE_MAX];

    size_t start = 0;
    size_t length = 0;

    if (line == NULL)
    {
        return COMMAND_INVALID;
    }

    /* Check command length without overflowing the local buffer. */
    while (length < sizeof(normalized) && line[length] != '\0')
    {
        length++;
    }

    if (length == sizeof(normalized))
    {
        return COMMAND_INVALID;
    }

    /* Remove leading whitespace. */
    while (start < length &&
           isspace((unsigned char)line[start]))
    {
        start++;
    }

    /* Remove trailing whitespace. */
    while (length > start &&
           isspace((unsigned char)line[length - 1]))
    {
        length--;
    }

    if (start == length)
    {
        return COMMAND_INVALID;
    }

    memcpy(normalized, line + start, length - start);

    normalized[length - start] = '\0';

    if (strcmp(normalized, "STATUS") == 0)
    {
        return COMMAND_STATUS;
    }

    return COMMAND_UNKNOWN;
}

/* Initializes the shared runtime status structure. */
int hub_status_init(HubRuntimeStatus *status)
{
    if (status == NULL || status->initialized)
    {
        return 0;
    }

    if (!InitializeCriticalSectionEx(&status->lock, 0, 0))
    {
        return 0;
    }

    status->latest_sample = (SensorSample){0};
    status->has_sample = 0;
    status->initialized = 1;

    return 1;
}

/* Updates the latest generated sample. */
int hub_status_update(
    HubRuntimeStatus *status,
    const SensorSample *sample)
{
    if (status == NULL ||
        sample == NULL ||
        !status->initialized)
    {
        return 0;
    }

    EnterCriticalSection(&status->lock);

    status->latest_sample = *sample;
    status->has_sample = 1;

    LeaveCriticalSection(&status->lock);

    return 1;
}

/* Retrieves a consistent copy of the latest sample. */
int hub_status_snapshot(
    HubRuntimeStatus *status,
    SensorSample *sample,
    int *has_sample)
{
    if (status == NULL ||
        sample == NULL ||
        has_sample == NULL ||
        !status->initialized)
    {
        return 0;
    }

    EnterCriticalSection(&status->lock);

    *sample = status->latest_sample;
    *has_sample = status->has_sample;

    LeaveCriticalSection(&status->lock);

    return 1;
}

/* Releases the synchronization resource after all users stop. */
void hub_status_destroy(HubRuntimeStatus *status)
{
    if (status == NULL || !status->initialized)
    {
        return;
    }

    DeleteCriticalSection(&status->lock);

    status->initialized = 0;
}

/* Processes a command and prepares the corresponding response. */
CommandResult command_handle_line(
    const char *line,
    HubRuntimeStatus *status,
    HubQueue *queue,
    const HubConfig *config,
    char *response,
    size_t response_capacity,
    size_t *response_length)
{
    CommandResult command;
    SensorSample sample = {0};

    size_t queue_count;
    uint64_t dropped_count;

    int has_sample;
    int written;

    const char *alarm_state;

    if (status == NULL ||
        queue == NULL ||
        config == NULL ||
        response == NULL ||
        response_capacity == 0 ||
        response_length == NULL)
    {
        return COMMAND_PROCESS_ERROR;
    }

    *response_length = 0;
    response[0] = '\0';

    command = command_parse_line(line);

    /* Reject malformed command input. */
    if (command == COMMAND_INVALID)
    {
        return COMMAND_INVALID;
    }

    /* Return an error response for unsupported commands. */
    if (command == COMMAND_UNKNOWN)
    {
        written = snprintf(
            response,
            response_capacity,
            "ERROR unknown_command\n"
        );

        if (written < 0 || (size_t)written >= response_capacity)
        {
            response[0] = '\0';
            return COMMAND_PROCESS_ERROR;
        }

        *response_length = (size_t)written;

        return COMMAND_UNKNOWN;
    }

    /* Get a safe copy of the latest sensor information. */
    if (!hub_status_snapshot(status, &sample, &has_sample))
    {
        return COMMAND_PROCESS_ERROR;
    }

    /* Retrieve queue occupancy and dropped-reading statistics. */
    if (!queue_get_stats(queue, &queue_count, &dropped_count))
    {
        return COMMAND_PROCESS_ERROR;
    }

    /* Prepare the response when no sensor sample exists yet. */
    if (!has_sample)
    {
        written = snprintf(
            response,
            response_capacity,
            "STATUS state=RUNNING sample=NONE "
            "queue=%zu/%u dropped=%" PRIu64 "\n",
            queue_count,
            config->queue_capacity,
            dropped_count
        );
    }
    else
    {
        alarm_state =
            sample.alarm_active ? "ACTIVE" : "CLEAR";

        written = snprintf(
            response,
            response_capacity,
            "STATUS state=RUNNING "
            "seq=%" PRIu64
            " temp=%.1f"
            " battery=%.1f"
            " alarm=%s"
            " queue=%zu/%u"
            " dropped=%" PRIu64 "\n",
            sample.sequence_number,
            (double)sample.temperature_c,
            (double)sample.battery_percent,
            alarm_state,
            queue_count,
            config->queue_capacity,
            dropped_count
        );
    }

    if (written < 0 || (size_t)written >= response_capacity)
    {
        response[0] = '\0';
        return COMMAND_PROCESS_ERROR;
    }

    *response_length = (size_t)written;

    return COMMAND_STATUS;
}
