/*build command and order :cl /std:c17 /W4 /TC /D_CRT_SECURE_NO_WARNINGS main.c config.c sensor.c sheduler.c threading.c queue.c telemetry.c network.c command.c logger.c recovery.c app.c workers.c /Fe:Task62.exe /link Ws2_32.lib
build command2: cl /std:c17 /W4 /TC /D_CRT_SECURE_NO_WARNINGS receiver.c /Fe:Receiver.exe /link Ws2_32.lib
in one terminal run first :Receiver.exe 5000
in another terminal run:Task62.exe*/
#include "app.h"
#include "workers.h"
#include "recovery.h"

#include <stdio.h>
#include <stdlib.h>

/* Used by the console control handler to request shutdown. */
static HANDLE console_stop_event = NULL;

/* Handles Ctrl+C and Ctrl+Break without terminating the process abruptly. */
static BOOL WINAPI console_control_handler(DWORD control_type)
{
    if (control_type == CTRL_C_EVENT ||
        control_type == CTRL_BREAK_EVENT)
    {
        if (console_stop_event != NULL)
        {
            SetEvent(console_stop_event);
        }

        return TRUE;
    }

    return FALSE;
}


/* Retries TCP connection while allowing application shutdown. */
static int connect_until_available(HubApplication *app)
{
    for (;;)
    {
        RecoveryResult result;

        result = recovery_connect_with_retry(
            &app->network,
            app->config.target_ip,
            app->config.target_port,
            app->stop_signal.handle,
            &app->logger,
            RECOVERY_MAX_ATTEMPTS,
            RECOVERY_RETRY_DELAY_MS
        );

        if (result == RECOVERY_CONNECTED)
        {
            return 1;
        }

        if (result == RECOVERY_STOPPED)
        {
            return 0;
        }

        if (result == RECOVERY_ERROR)
        {
            logger_write(
                &app->logger,
                "ERROR",
                "Network connection cannot be established due to an invalid configuration or internal error."
            );

            return -1;
        }

        logger_write(
            &app->logger,
            "WARN",
            "Recovery attempt group exhausted. Retrying after a delay."
        );

        /* Continue retrying, but allow shutdown to interrupt the wait. */
        DWORD wait_result = WaitForSingleObject(
            app->stop_signal.handle,
            RECOVERY_RETRY_DELAY_MS
        );

        if (wait_result == WAIT_OBJECT_0)
        {
            return 0;
        }

        if (wait_result != WAIT_TIMEOUT)
        {
            return -1;
        }
    }
}

/* Starts the telemetry and command-reception workers. */
static int start_network_workers(HubApplication *app)
{
    if (!hub_thread_start(
            &app->telemetry_thread,
            telemetry_worker,
            app))
    {
        logger_write(
            &app->logger,
            "ERROR",
            "Unable to start telemetry worker."
        );

        return 0;
    }

    if (!hub_thread_start(
            &app->command_thread,
            command_worker,
            app))
    {
        logger_write(
            &app->logger,
            "ERROR",
            "Unable to start command worker."
        );

        return 0;
    }

    logger_write(
        &app->logger,
        "INFO",
        "Network workers started."
    );

    return 1;
}

/* Stops failed network workers, reconnects and starts them again. */
static int handle_network_recovery(HubApplication *app)
{
    logger_write(
        &app->logger,
        "WARN",
        "Network failure detected. Beginning recovery."
    );

    /*
     * Disable further socket operations and wake workers
     * that might currently be blocked in network operations.
     */
    if (app->network.connected)
    {
        if (shutdown(app->network.socket, SD_BOTH) == SOCKET_ERROR)
        {
            logger_write(
                &app->logger,
                "WARN",
                "Socket shutdown returned error=%d",
                WSAGetLastError()
            );
        }
    }

    /* Wait for the command worker to stop using the socket. */
    if (app->command_thread.handle != NULL)
    {
        if (!hub_thread_join(&app->command_thread, NULL))
        {
            logger_write(
                &app->logger,
                "ERROR",
                "Unable to stop command worker during recovery."
            );

            return 0;
        }
    }

    /* Wait for the telemetry worker to stop using the socket. */
    if (app->telemetry_thread.handle != NULL)
    {
        if (!hub_thread_join(&app->telemetry_thread, NULL))
        {
            logger_write(
                &app->logger,
                "ERROR",
                "Unable to stop telemetry worker during recovery."
            );

            return 0;
        }
    }

    /* Release the previous connection after all users have stopped. */
    if (!network_close(&app->network))
    {
        logger_write(
            &app->logger,
            "ERROR",
            "Unable to close previous TCP connection."
        );

        return 0;
    }

    /* Clear the event only after both network workers have stopped. */
    if (!ResetEvent(app->network_failure_event))
    {
        return 0;
    }

    /* Retry until the receiver becomes available or shutdown is requested. */
    int connection_result = connect_until_available(app);

    if (connection_result != 1)
    {
        return 0;
    }

    /* Restart both network workers using the new connection. */
    if (!start_network_workers(app))
    {
        return 0;
    }

    logger_write(
        &app->logger,
        "INFO",
        "Network communication successfully recovered."
    );

    printf("\n[NETWORK] Connection recovered.\n");

    return 1;
}

/* Main application entry point. */
int main(void)
{
    HubApplication app;

    int handler_registered = 0;
    int exit_status = EXIT_FAILURE;
    int shutdown_success;

    /* Initialize all application handles and resource states. */
    app_context_init(&app);

    printf("Starting Virtual Sensor Hub...\n");

    /* Load and validate configuration before starting the system. */
    if (!config_load("config.txt", &app.config))
    {
        fprintf(stderr, "Hub startup failed: invalid configuration.\n");
        return EXIT_FAILURE;
    }

    /* Initialize the logger. */
    if (!logger_init(&app.logger, "storage/sensor.log"))
    {
        fprintf(stderr, "Hub startup failed: logger initialization.\n");
        goto cleanup;
    }

    logger_write(&app.logger, "INFO", "Virtual Sensor Hub starting.");

    /* Initialize the sensor simulator. */
    if (!sensor_simulator_init(&app.sensor))
    {
        logger_write(&app.logger, "ERROR", "Sensor initialization failed.");
        goto cleanup;
    }

    /* Initialize shared sensor runtime status. */
    if (!hub_status_init(&app.runtime_status))
    {
        logger_write(&app.logger, "ERROR", "Runtime status initialization failed.");
        goto cleanup;
    }

    /* Initialize the bounded queue using configuration capacity. */
    if (!queue_init(&app.queue, app.config.queue_capacity))
    {
        logger_write(&app.logger, "ERROR", "Queue initialization failed.");
        goto cleanup;
    }

    /* Initialize the periodic sampling timer. */
    if (!scheduler_init(
            &app.scheduler,
            app.config.sampling_interval_ms))
    {
        logger_write(&app.logger, "ERROR", "Scheduler initialization failed.");
        goto cleanup;
    }

    /* Create the application shutdown event. */
    if (!hub_stop_signal_init(&app.stop_signal))
    {
        logger_write(&app.logger, "ERROR", "Shutdown event creation failed.");
        goto cleanup;
    }

    /* Create the manual-reset network failure event. */
    app.network_failure_event = CreateEventW(
        NULL,
        TRUE,
        FALSE,
        NULL
    );

    if (app.network_failure_event == NULL)
    {
        logger_write(&app.logger, "ERROR", "Network failure event creation failed.");
        goto cleanup;
    }

    /* Initialize Winsock and the network send lock. */
    if (!network_init(&app.network))
    {
        logger_write(
            &app.logger,
            "ERROR",
            "Network initialization failed. Error=%d",
            app.network.last_error
        );

        goto cleanup;
    }

    /* Register graceful console shutdown handling. */
    console_stop_event = app.stop_signal.handle;

    if (!SetConsoleCtrlHandler(console_control_handler, TRUE))
    {
        logger_write(&app.logger, "ERROR", "Console control handler registration failed.");
        console_stop_event = NULL;
        goto cleanup;
    }

    handler_registered = 1;

    /* Start sampling independently of network availability. */
    if (!hub_thread_start(
            &app.sampling_thread,
            sampling_worker,
            &app))
    {
        logger_write(&app.logger, "ERROR", "Unable to start sampling worker.");
        goto cleanup;
    }

    logger_write(&app.logger, "INFO", "Sampling worker started.");

    printf("Sensor sampling started.\n");
    printf("Connecting to receiver at %s:%hu...\n",
           app.config.target_ip,
           app.config.target_port);

    /* Connect to the receiver, retrying when necessary. */
    int connection_result = connect_until_available(&app);

    if (connection_result == 0)
    {
        /* Shutdown was requested while waiting for the receiver. */
        exit_status = EXIT_SUCCESS;
        goto cleanup;
    }

    if (connection_result < 0)
    {
        goto cleanup;
    }

    /* Start telemetry and command-reception workers. */
    if (!start_network_workers(&app))
    {
        goto cleanup;
    }

    printf("Virtual Sensor Hub is running.\n");
    printf("Press Ctrl+C to shut down cleanly.\n");

    logger_write(&app.logger, "INFO", "Virtual Sensor Hub running.");

    exit_status = EXIT_SUCCESS;

    /* Supervise shutdown and network failures. */
    for (;;)
    {
        HANDLE events[2];

        DWORD wait_result;

        events[0] = app.stop_signal.handle;
        events[1] = app.network_failure_event;

        wait_result = WaitForMultipleObjects(
            2,
            events,
            FALSE,
            INFINITE
        );

        if (wait_result == WAIT_OBJECT_0)
        {
            /* Application shutdown requested. */
            break;
        }

        if (wait_result == WAIT_OBJECT_0 + 1)
        {
            /* Network failure detected. */
            if (!handle_network_recovery(&app))
            {
                if (WaitForSingleObject(
                        app.stop_signal.handle, 0) != WAIT_OBJECT_0)
                {
                    logger_write(
                        &app.logger,
                        "ERROR",
                        "Network recovery could not continue."
                    );
                }

                SetEvent(app.stop_signal.handle);

                break;
            }

            continue;
        }

        /* Unexpected wait failure. */
        logger_write(
            &app.logger,
            "ERROR",
            "Application controller wait failed. Error=%lu",
            (unsigned long)GetLastError()
        );

        SetEvent(app.stop_signal.handle);

        exit_status = EXIT_FAILURE;

        break;
    }

cleanup:

    /* Unregister the handler before its event is destroyed. */
    if (handler_registered)
    {
        SetConsoleCtrlHandler(console_control_handler, FALSE);
    }

    console_stop_event = NULL;

    printf("\nStopping Virtual Sensor Hub...\n");

    /* Coordinate shutdown and release initialized application resources. */
    shutdown_success = app_shutdown(&app);

    if (!shutdown_success)
    {
        fprintf(stderr, "Warning: One or more cleanup operations failed.\n");
        exit_status = EXIT_FAILURE;
    }

    /* Release the controller's network failure event after workers stop. */
    if (shutdown_success &&
        app.network_failure_event != NULL)
    {
        if (!CloseHandle(app.network_failure_event))
        {
            fprintf(stderr, "Unable to close network failure event.\n");
            exit_status = EXIT_FAILURE;
        }
        else
        {
            app.network_failure_event = NULL;
        }
    }

    printf("Virtual Sensor Hub stopped.\n");

    return exit_status;
}
