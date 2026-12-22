
#ifndef WORKERS_H
#define WORKERS_H

#include "app.h"

/* Sampling worker executed by the sampling thread. */
unsigned __stdcall sampling_worker(void *argument);

/* Telemetry worker executed by the telemetry thread. */
unsigned __stdcall telemetry_worker(void *argument);

/* Command reception worker executed by the command thread. */
unsigned __stdcall command_worker(void *argument);

#endif
