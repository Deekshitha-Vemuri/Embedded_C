
#ifndef SCHEDULER_H
#define SCHEDULER_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

/* Describes the result of waiting for the next sampling interval. */
typedef enum
{
    SCHEDULER_ERROR = -1,
    SCHEDULER_STOP = 0,
    SCHEDULER_TICK = 1

} SchedulerResult;

/* Stores the Windows timer handle. */
typedef struct
{
    HANDLE timer;

} HubScheduler;

/* Creates and activates the periodic sampling timer. */
int scheduler_init(
    HubScheduler *scheduler,
    unsigned int interval_ms
);

/* Waits for a timer tick or a shutdown request. */
SchedulerResult scheduler_wait_next(
    HubScheduler *scheduler,
    HANDLE stop_event
);

/* Releases the timer resource. */
void scheduler_destroy(HubScheduler *scheduler);

#endif
