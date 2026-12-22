
#include "sheduler.h"

#include <stdint.h>
#include <stddef.h>

/* Creates and configures the periodic sampling timer. */
int scheduler_init(
    HubScheduler *scheduler,
    unsigned int interval_ms)
{
    LARGE_INTEGER due_time;

    if (scheduler == NULL ||
        interval_ms < 100 ||
        interval_ms > 60000)
    {
        return 0;
    }

    scheduler->timer = NULL;

    /* Create an unnamed synchronization timer. */
    scheduler->timer =
        CreateWaitableTimerW(NULL, FALSE, NULL);

    if (scheduler->timer == NULL)
    {
        return 0;
    }

    /*
     * Convert milliseconds into 100-nanosecond units.
     * Negative value specifies a relative initial delay.
     */
    due_time.QuadPart =
        -((LONGLONG)interval_ms * 10000LL);

    /* Activate the timer with a repeating interval. */
    if (!SetWaitableTimer(
            scheduler->timer,
            &due_time,
            (LONG)interval_ms,
            NULL,
            NULL,
            FALSE))
    {
        CloseHandle(scheduler->timer);
        scheduler->timer = NULL;

        return 0;
    }

    return 1;
}

/* Waits until the timer expires or shutdown is requested. */
SchedulerResult scheduler_wait_next(
    HubScheduler *scheduler,
    HANDLE stop_event)
{
    HANDLE handles[2];
    DWORD result;

    if (scheduler == NULL ||
        scheduler->timer == NULL ||
        stop_event == NULL)
    {
        return SCHEDULER_ERROR;
    }

    /* Timer is first and shutdown event is second. */
    handles[0] = scheduler->timer;
    handles[1] = stop_event;

    result = WaitForMultipleObjects(
        2,
        handles,
        FALSE,
        INFINITE
    );

    if (result == WAIT_OBJECT_0)
    {
        return SCHEDULER_TICK;
    }

    if (result == WAIT_OBJECT_0 + 1)
    {
        return SCHEDULER_STOP;
    }

    return SCHEDULER_ERROR;
}

/* Releases the Windows timer handle. */
void scheduler_destroy(HubScheduler *scheduler)
{
    if (scheduler == NULL)
    {
        return;
    }

    if (scheduler->timer != NULL)
    {
        CloseHandle(scheduler->timer);
        scheduler->timer = NULL;
    }
}
