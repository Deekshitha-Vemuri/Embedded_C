
#ifndef APP_H
#define APP_H

#include "config.h"
#include "sensor.h"
#include "sheduler.h"
#include "threading.h"
#include "queue.h"
#include "command.h"
#include "network.h"
#include "logger.h"

/* Owns the resources used by the Virtual Sensor Hub. */
typedef struct
{
    HubConfig config;

    SensorSimulator sensor;
    HubScheduler scheduler;

    HubStopSignal stop_signal;

    HubQueue queue;
    HubRuntimeStatus runtime_status;

    HubLogger logger;
    NetworkConnection network;

    /* Signals network failures to the application controller. */
    HANDLE network_failure_event;

    /* Preserves a sample during network reconnection. */
    SensorSample pending_telemetry_sample;
    int has_pending_telemetry_sample;

    HubThread sampling_thread;
    HubThread telemetry_thread;
    HubThread command_thread;

    int shutdown_complete;

} HubApplication;
HANDLE network_failure_event;

/* Preserves a sample if telemetry transmission fails. */
SensorSample pending_telemetry_sample;
int has_pending_telemetry_sample;
/* Initializes all application resources to safe empty states. */
void app_context_init(HubApplication *app);

/* Coordinates worker shutdown and releases initialized resources. */
int app_shutdown(HubApplication *app);

#endif
