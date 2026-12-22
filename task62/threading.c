
#include "threading.h"

#include <process.h>
#include <stdint.h>

/* Creates a manual-reset shutdown event. */
int hub_stop_signal_init(HubStopSignal *signal)
{
    if (signal == NULL || signal->handle != NULL)
    {
        return 0;
    }

    signal->handle = CreateEventW(
        NULL,
        TRUE,
        FALSE,
        NULL
    );

    if (signal->handle == NULL)
    {
        return 0;
    }

    return 1;
}

/* Signals the application shutdown event. */
int hub_stop_signal_request(HubStopSignal *signal)
{
    if (signal == NULL || signal->handle == NULL)
    {
        return 0;
    }

    return SetEvent(signal->handle) != 0;
}

/* Closes the shutdown event after workers have stopped. */
int hub_stop_signal_destroy(HubStopSignal *signal)
{
    if (signal == NULL)
    {
        return 0;
    }

    if (signal->handle == NULL)
    {
        return 1;
    }

    if (!CloseHandle(signal->handle))
    {
        return 0;
    }

    signal->handle = NULL;

    return 1;
}

/* Creates and starts a worker thread. */
int hub_thread_start(
    HubThread *thread,
    HubThreadEntry entry,
    void *argument)
{
    uintptr_t raw_handle;

    if (thread == NULL ||
        entry == NULL ||
        thread->handle != NULL)
    {
        return 0;
    }

    raw_handle = _beginthreadex(
        NULL,
        0,
        entry,
        argument,
        0,
        NULL
    );

    if (raw_handle == 0)
    {
        return 0;
    }

    thread->handle = (HANDLE)raw_handle;

    return 1;
}

/* Waits for a worker to terminate and releases its handle. */
int hub_thread_join(
    HubThread *thread,
    DWORD *thread_exit_code)
{
    DWORD exit_code;
    DWORD wait_result;

    if (thread == NULL || thread->handle == NULL)
    {
        return 0;
    }

    /* Wait until the worker thread finishes. */
    wait_result = WaitForSingleObject(
        thread->handle,
        INFINITE
    );

    if (wait_result != WAIT_OBJECT_0)
    {
        return 0;
    }

    /* Obtain the worker's exit status. */
    if (!GetExitCodeThread(thread->handle, &exit_code))
    {
        return 0;
    }

    if (thread_exit_code != NULL)
    {
        *thread_exit_code = exit_code;
    }

    /* Release the completed thread handle. */
    if (!CloseHandle(thread->handle))
    {
        return 0;
    }

    thread->handle = NULL;

    return 1;
}
