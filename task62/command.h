
#ifndef COMMAND_H
#define COMMAND_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "queue.h"
#include "sensor.h"

/* Maximum length of one incoming command line. */
#define COMMAND_LINE_MAX 128

/* Results returned by the command processor. */
typedef enum
{
    COMMAND_PROCESS_ERROR = -1,
    COMMAND_INVALID = 0,
    COMMAND_UNKNOWN = 1,
    COMMAND_STATUS = 2

} CommandResult;

/* Stores the latest sensor information shared between threads. */
typedef struct
{
    SensorSample latest_sample;

    int has_sample;
    int initialized;

    CRITICAL_SECTION lock;

} HubRuntimeStatus;

/* Initializes shared runtime status. */
int hub_status_init(HubRuntimeStatus *status);

/* Updates the latest sensor sample safely. */
int hub_status_update(
    HubRuntimeStatus *status,
    const SensorSample *sample
);

/* Copies the latest sensor information safely. */
int hub_status_snapshot(
    HubRuntimeStatus *status,
    SensorSample *sample,
    int *has_sample
);

/* Releases the runtime status synchronization resource. */
void hub_status_destroy(HubRuntimeStatus *status);

/* Processes one complete command and generates its response. */
CommandResult command_handle_line(
    const char *line,
    HubRuntimeStatus *status,
    HubQueue *queue,
    const HubConfig *config,
    char *response,
    size_t response_capacity,
    size_t *response_length
);

#endif
