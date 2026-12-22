
#include "app.h"

#include <string.h>

/* Initializes the application context before resource creation. */
void app_context_init(HubApplication *app)
{
    if (app == NULL)
    {
        return;
    }

    /*
     * All handles, flags, pointers and thread objects
     * start in their zero-initialized state.
     */
    memset(app, 0, sizeof(*app));

    /*
     * Windows uses INVALID_SOCKET to represent
     * an uninitialized socket.
     */
    app->network.socket = INVALID_SOCKET;
}

/* Waits for a worker and reports an unexpected exit code. */
static int app_join_worker(
    HubApplication *app,
    HubThread *thread,
    const char *thread_name)
{
    DWORD exit_code = 0;

    if (thread->handle == NULL)
    {
        return 1;
    }

    if (!hub_thread_join(thread, &exit_code))
    {
        return 0;
    }

    if (exit_code != 0 && app->logger.initialized)
    {
        logger_write(
            &app->logger,
            "WARN",
            "%s worker exited with code %lu.",
            thread_name,
            (unsigned long)exit_code
        );
    }

    return 1;
}

/* Stops all workers and releases application resources safely. */
int app_shutdown(HubApplication *app)
{
    int success = 1;

    size_t pending_samples = 0;
    uint64_t dropped_samples = 0;

    int workers_started;

    if (app == NULL)
    {
        return 0;
    }

    if (app->shutdown_complete)
    {
        return 1;
    }

    workers_started =
        app->sampling_thread.handle != NULL ||
        app->telemetry_thread.handle != NULL ||
        app->command_thread.handle != NULL;

    /*
     * Worker threads require a valid shutdown event
     * so they can respond to the shutdown request.
     */
    if (workers_started && app->stop_signal.handle == NULL)
    {
        return 0;
    }

    /* Request shutdown and notify the worker threads. */
    if (app->stop_signal.handle != NULL)
    {
        if (!hub_stop_signal_request(&app->stop_signal))
        {
            return 0;
        }
    }

    /*
     * Stop the producer first.
     * This ensures it cannot insert additional samples
     * after the queue is closed.
     */
    if (!app_join_worker(
            app,
            &app->sampling_thread,
            "Sampling"))
    {
        return 0;
    }

    /*
     * Close the queue after sampling has stopped.
     * Waiting consumers are awakened, and existing
     * samples can still be retrieved.
     */
    if (app->queue.initialized)
    {
        queue_close(&app->queue);
    }

    /* Stop command reception before releasing the socket. */
    if (!app_join_worker(
            app,
            &app->command_thread,
            "Command"))
    {
        return 0;
    }

    /*
     * The telemetry worker drains remaining queued samples
     * and exits when the closed queue becomes empty.
     */
    if (!app_join_worker(
            app,
            &app->telemetry_thread,
            "Telemetry"))
    {
        return 0;
    }

    /* Record samples that could not be transmitted. */
    if (app->queue.initialized)
    {
        if (queue_get_stats(
                &app->queue,
                &pending_samples,
                &dropped_samples))
        {
            if (pending_samples > 0 &&
                app->logger.initialized)
            {
                logger_write(
                    &app->logger,
                    "WARN",
                    "%zu samples remained unsent during shutdown.",
                    pending_samples
                );
            }
        }
    }

    /* Finish the TCP sending direction after all workers stop. */
    if (app->network.connected)
    {
        if (!network_finish_sending(&app->network))
        {
            success = 0;

            if (app->logger.initialized)
            {
                logger_write(
                    &app->logger,
                    "WARN",
                    "Unable to finish TCP sending. Winsock error=%d",
                    app->network.last_error
                );
            }
        }
    }

    /* Release the connected socket. */
    if (app->network.socket != INVALID_SOCKET)
    {
        if (!network_close(&app->network))
        {
            success = 0;
        }
    }

    /*
     * All threads using the timer, queue and runtime status
     * have now stopped, so these resources can be released.
     */
    scheduler_destroy(&app->scheduler);

    queue_destroy(&app->queue);

    hub_status_destroy(&app->runtime_status);

    /* Log shutdown before closing the log file. */
    if (app->logger.initialized)
    {
        logger_write(
            &app->logger,
            "INFO",
            "Hub shutdown completed. Pending=%zu Dropped=%llu.",
            pending_samples,
            (unsigned long long)dropped_samples
        );

        if (!logger_destroy(&app->logger))
        {
            success = 0;
        }
    }

    /*
     * Destroy Winsock only when the socket has been closed.
     */
    if (app->network.socket == INVALID_SOCKET)
    {
        if (!network_destroy(&app->network))
        {
            success = 0;
        }
    }

    /* Destroy the shutdown event after every worker has stopped. */
    if (app->stop_signal.handle != NULL)
    {
        if (!hub_stop_signal_destroy(&app->stop_signal))
        {
            success = 0;
        }
    }

    app->shutdown_complete = success;

    return success;
}
