
#include "recovery.h"

#include <stdio.h>

/* Waits for the retry delay or an application shutdown request. */
static int recovery_wait_or_stop(
    HANDLE stop_event,
    DWORD retry_delay_ms)
{
    DWORD result;

    result = WaitForSingleObject(
        stop_event,
        retry_delay_ms
    );

    if (result == WAIT_OBJECT_0)
    {
        return 0;   /* Shutdown requested. */
    }

    if (result == WAIT_TIMEOUT)
    {
        return 1;   /* Retry delay elapsed. */
    }

    return -1;      /* Waiting failed. */
}

/* Repeatedly attempts to connect until success or retry exhaustion. */
RecoveryResult recovery_connect_with_retry(
    NetworkConnection *connection,
    const char *target_ip,
    unsigned short target_port,
    HANDLE stop_event,
    HubLogger *logger,
    unsigned int max_attempts,
    DWORD retry_delay_ms)
{
    if (connection == NULL ||
        target_ip == NULL ||
        stop_event == NULL ||
        logger == NULL ||
        !logger->initialized ||
        !connection->winsock_started ||
        connection->socket != INVALID_SOCKET ||
        target_port == 0 ||
        max_attempts == 0 ||
        retry_delay_ms == 0)
    {
        return RECOVERY_ERROR;
    }

    for (unsigned int attempt = 1;
         attempt <= max_attempts;
         attempt++)
    {
        DWORD stop_result;

        /* Do not start another connection attempt during shutdown. */
        stop_result = WaitForSingleObject(stop_event, 0);

        if (stop_result == WAIT_OBJECT_0)
        {
            return RECOVERY_STOPPED;
        }

        if (stop_result != WAIT_TIMEOUT)
        {
            return RECOVERY_ERROR;
        }

        /* Attempt to connect to the configured receiver. */
        if (network_connect(
                connection,
                target_ip,
                target_port))
        {
            logger_write(
                logger,
                "INFO",
                "Connected to telemetry receiver at %s:%hu",
                target_ip,
                target_port
            );

            return RECOVERY_CONNECTED;
        }

        /* Record the failed connection attempt. */
        logger_write(
            logger,
            "WARN",
            "Connection attempt %u/%u failed. Winsock error=%d",
            attempt,
            max_attempts,
            connection->last_error
        );

        /* Do not retry an invalid destination configuration. */
        if (connection->last_error == WSAEINVAL ||
            connection->last_error == WSAEAFNOSUPPORT ||
            connection->last_error == WSAEFAULT)
        {
            logger_write(
                logger,
                "ERROR",
                "Network destination configuration is invalid."
            );

            return RECOVERY_ERROR;
        }

        /* Stop when the maximum attempt count is reached. */
        if (attempt == max_attempts)
        {
            break;
        }

        logger_write(
            logger,
            "INFO",
            "Waiting %lu ms before the next connection attempt.",
            (unsigned long)retry_delay_ms
        );

        /* Wait without preventing shutdown from being requested. */
     int wait_result = recovery_wait_or_stop(
    stop_event,
    retry_delay_ms
);

if (wait_result < 0)
        {
            logger_write(
                logger,
                "INFO",
                "Network recovery cancelled during shutdown."
            );

            return RECOVERY_STOPPED;
        }

        if (wait_result == RECOVERY_ERROR)
        {
            logger_write(
                logger,
                "ERROR",
                "Unable to wait during network recovery."
            );

            return RECOVERY_ERROR;
        }
    }

    logger_write(
        logger,
        "ERROR",
        "Network connection recovery exhausted all %u attempts.",
        max_attempts
    );

    return RECOVERY_EXHAUSTED;
}
