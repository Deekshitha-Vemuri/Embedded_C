
#ifndef RECOVERY_H
#define RECOVERY_H

#include "network.h"
#include "logger.h"

/* Initial network recovery policy. */
#define RECOVERY_MAX_ATTEMPTS 5u
#define RECOVERY_RETRY_DELAY_MS 2000u

/* Results returned by the recovery process. */
typedef enum
{
    RECOVERY_ERROR = -1,
    RECOVERY_STOPPED = 0,
    RECOVERY_CONNECTED = 1,
    RECOVERY_EXHAUSTED = 2

} RecoveryResult;

/* Retries a TCP connection until success, shutdown or exhaustion. */
RecoveryResult recovery_connect_with_retry(
    NetworkConnection *connection,
    const char *target_ip,
    unsigned short target_port,
    HANDLE stop_event,
    HubLogger *logger,
    unsigned int max_attempts,
    DWORD retry_delay_ms
);

#endif
