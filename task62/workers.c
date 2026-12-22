
#include "workers.h"
#include "telemetry.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

/* Sampling worker: generates and queues sensor readings. */
unsigned __stdcall sampling_worker(void *argument)
{
    HubApplication *app = argument;
    SensorSample sample;

    if (app == NULL ||
        app->stop_signal.handle == NULL)
    {
        return 1;
    }

    for (;;)
    {
        SchedulerResult result;

        /* Wait for the next sampling interval or shutdown. */
        result = scheduler_wait_next(
            &app->scheduler,
            app->stop_signal.handle);

        if (result == SCHEDULER_STOP)
        {
            break;
        }

        if (result == SCHEDULER_ERROR)
        {
            logger_write(
                &app->logger,
                "ERROR",
                "Sampling scheduler failed.");

            SetEvent(app->stop_signal.handle);
            return 1;
        }

        /* Generate a complete sensor reading. */
        if (!sensor_generate_sample(
                &app->sensor,
                app->config.temperature_threshold,
                &sample))
        {
            logger_write(
                &app->logger,
                "ERROR",
                "Sensor sample generation failed.");

            SetEvent(app->stop_signal.handle);
            return 1;
        }
        // Display every generated sensor reading.
// Alarm readings get a separate label so they stand out.

const char *display_label =
    sample.alarm_active ? "ALARM" : "METRIC";

const char *status =
    sample.alarm_active ? "ALARM" : "NORMAL";

printf("[%s] seq=%llu temp=%.1f C battery=%.1f%% status=%s\n",
       display_label,
       (unsigned long long)sample.sequence_number,
       sample.temperature_c,
       sample.battery_percent,
       status);

        /* Update the shared latest sensor status. */
        if (!hub_status_update(&app->runtime_status, &sample))
        {
            logger_write(
                &app->logger,
                "ERROR",
                "Unable to update runtime sensor status.");

            SetEvent(app->stop_signal.handle);
            return 1;
        }

        /* Persist the generated sensor reading. */
        logger_log_sample(&app->logger, &sample);

        /* Insert the reading into the bounded queue. */
        QueueResult queue_result = queue_push(
            &app->queue,
            &sample);

        if (queue_result == QUEUE_FULL)
        {
            logger_write(
                &app->logger,
                "WARN",
                "Queue full. Sample dropped. Sequence=%" PRIu64,
                sample.sequence_number);
        }
        else if (queue_result == QUEUE_CLOSED)
        {
            break;
        }
        else if (queue_result == QUEUE_ERROR)
        {
            logger_write(
                &app->logger,
                "ERROR",
                "Unable to insert sensor sample into queue.");

            SetEvent(app->stop_signal.handle);
            return 1;
        }
    }

    return 0;
}

/* Telemetry worker: dequeues, encodes and transmits sensor samples. */
unsigned __stdcall telemetry_worker(void *argument)
{
    HubApplication *app = argument;

    char message[TELEMETRY_BUFFER_SIZE];

    if (app == NULL ||
        app->network_failure_event == NULL)
    {
        return 1;
    }

    for (;;)
    {
        size_t encoded_length = 0;

        /* Stop this worker when the connection must be replaced. */
        if (WaitForSingleObject(
                app->network_failure_event, 0) == WAIT_OBJECT_0)
        {
            break;
        }

        /*
         * Preserve the pending sample across network reconnections.
         * Only dequeue another sample when none is pending.
         */
        if (!app->has_pending_telemetry_sample)
        {
            QueueResult result = queue_pop_wait(
                &app->queue,
                &app->pending_telemetry_sample,
                500);

            if (result == QUEUE_EMPTY)
            {
                continue;
            }

            if (result == QUEUE_CLOSED)
            {
                break;
            }

            if (result == QUEUE_ERROR)
            {
                logger_write(
                    &app->logger,
                    "ERROR",
                    "Telemetry queue retrieval failed.");

                SetEvent(app->stop_signal.handle);
                return 1;
            }

            app->has_pending_telemetry_sample = 1;
        }

        /* Check whether a network failure occurred while waiting. */
        if (WaitForSingleObject(
                app->network_failure_event, 0) == WAIT_OBJECT_0)
        {
            break;
        }

        /* Convert the sample into a telemetry message. */
        if (!telemetry_encode(
                &app->pending_telemetry_sample,
                message,
                sizeof(message),
                &encoded_length))
        {
            logger_write(
                &app->logger,
                "ERROR",
                "Telemetry encoding failed for sequence=%" PRIu64,
                app->pending_telemetry_sample.sequence_number);

            /* Invalid samples are not transmitted. */
            app->has_pending_telemetry_sample = 0;
            continue;
        }

        /* Transmit the complete encoded message. */
        if (!network_send_all(
                &app->network,
                message,
                encoded_length))
        {
            logger_write(
                &app->logger,
                "ERROR",
                "Telemetry transmission failed. Winsock error=%d",
                app->network.last_error);

            /*
             * Keep the pending sample.
             * The controller will reconnect and restart this worker.
             */
            SetEvent(app->network_failure_event);

            return 1;
        }

        logger_write(
            &app->logger,
            "INFO",
            "Telemetry transmitted. Sequence=%" PRIu64,
            app->pending_telemetry_sample.sequence_number);

        /* Remove the pending marker after successful transmission. */
        app->has_pending_telemetry_sample = 0;
    }

    return 0;
}

/* Command worker: receives commands and sends generated responses. */
unsigned __stdcall command_worker(void *argument)
{
    HubApplication *app = argument;

    char receive_buffer[256];
    char command[COMMAND_LINE_MAX];

    size_t command_length = 0;

    int discarding_command = 0;

    if (app == NULL ||
        app->stop_signal.handle == NULL ||
        app->network_failure_event == NULL)
    {
        return 1;
    }

    for (;;)
    {
        size_t bytes_received = 0;

        /* Check application shutdown. */
        if (WaitForSingleObject(
                app->stop_signal.handle, 0) == WAIT_OBJECT_0)
        {
            break;
        }

        /* Check whether the network connection must be replaced. */
        if (WaitForSingleObject(
                app->network_failure_event, 0) == WAIT_OBJECT_0)
        {
            break;
        }

        NetworkResult result = network_receive(
            &app->network,
            receive_buffer,
            sizeof(receive_buffer),
            &bytes_received);

        if (result == NETWORK_TIMEOUT)
        {
            continue;
        }

        if (result == NETWORK_CLOSED ||
            result == NETWORK_ERROR)
        {
            logger_write(
                &app->logger,
                "WARN",
                "Command connection lost. Network result=%d Error=%d",
                result,
                app->network.last_error);

            SetEvent(app->network_failure_event);
            return 1;
        }

        /* Extract complete newline-delimited commands. */
        for (size_t i = 0; i < bytes_received; i++)
        {
            char ch = receive_buffer[i];

            if (ch == '\n')
            {
                if (discarding_command)
                {
                    logger_write(
                        &app->logger,
                        "WARN",
                        "Oversized command rejected.");

                    discarding_command = 0;
                    command_length = 0;

                    continue;
                }

                /* Remove optional carriage return. */
                if (command_length > 0 &&
                    command[command_length - 1] == '\r')
                {
                    command_length--;
                }

                command[command_length] = '\0';

                /* Ignore empty command lines. */
                if (command_length == 0)
                {
                    continue;
                }

                char response[256];
                size_t response_length = 0;

                CommandResult command_result =
                    command_handle_line(
                        command,
                        &app->runtime_status,
                        &app->queue,
                        &app->config,
                        response,
                        sizeof(response),
                        &response_length);

                if (command_result == COMMAND_INVALID)
                {
                    logger_write(
                        &app->logger,
                        "WARN",
                        "Invalid command received.");

                    /* Reset before processing the next command. */
                    command_length = 0;
                    continue;
                }

                if (command_result == COMMAND_PROCESS_ERROR)
                {
                    logger_write(
                        &app->logger,
                        "ERROR",
                        "Unable to process incoming command.");

                    command_length = 0;
                    continue;
                }

                if (command_result == COMMAND_STATUS)
                {
                    logger_write(
                        &app->logger,
                        "INFO",
                        "STATUS command processed.");
                }
                else if (command_result == COMMAND_UNKNOWN)
                {
                    logger_write(
                        &app->logger,
                        "WARN",
                        "Unknown command received.");
                }

                /* Send the prepared command response. */
                if (response_length > 0 &&
                    !network_send_all(
                        &app->network,
                        response,
                        response_length))
                {
                    logger_write(
                        &app->logger,
                        "ERROR",
                        "Command response transmission failed.");

                    SetEvent(app->network_failure_event);
                    return 1;
                }

                command_length = 0;
            }
            else if (ch == '\0')
            {
                discarding_command = 1;
                command_length = 0;
            }
            else if (!discarding_command)
            {
                if (command_length < sizeof(command) - 1)
                {
                    command[command_length++] = ch;
                }
                else
                {
                    discarding_command = 1;
                    command_length = 0;
                }
            }
        }
    }

    return 0;
}
