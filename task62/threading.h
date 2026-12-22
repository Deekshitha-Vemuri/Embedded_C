
#ifndef THREADING_H
#define THREADING_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

/* Function format required by _beginthreadex(). */
typedef unsigned (__stdcall *HubThreadEntry)(void *);

/* Stores a worker thread handle. */
typedef struct
{
    HANDLE handle;

} HubThread;

/* Stores the application shutdown event. */
typedef struct
{
    HANDLE handle;

} HubStopSignal;

/* Creates the shutdown event. */
int hub_stop_signal_init(HubStopSignal *signal);

/* Notifies all waiting workers about shutdown. */
int hub_stop_signal_request(HubStopSignal *signal);

/* Releases the shutdown event. */
int hub_stop_signal_destroy(HubStopSignal *signal);

/* Creates a worker thread. */
int hub_thread_start(
    HubThread *thread,
    HubThreadEntry entry,
    void *argument
);

/* Waits for a worker to finish and closes its handle. */
int hub_thread_join(
    HubThread *thread,
    DWORD *thread_exit_code
);

#endif
