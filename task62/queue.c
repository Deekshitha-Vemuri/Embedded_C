
#include "queue.h"

#include <stdlib.h>
#include <string.h>

/* Initializes the circular queue and its synchronization objects. */
int queue_init(HubQueue *queue, size_t capacity)
{
    if (queue == NULL || queue->initialized || capacity == 0)
    {
        return 0;
    }

    /* Prevent allocation-size overflow. */
    if (capacity > SIZE_MAX / sizeof(SensorSample))
    {
        return 0;
    }

    /* Allocate storage for the configured number of samples. */
    queue->items = calloc(capacity, sizeof(SensorSample));

    if (queue->items == NULL)
    {
        return 0;
    }

    /* Initialize the critical section. */
    if (!InitializeCriticalSectionEx(&queue->lock, 0, 0))
    {
        free(queue->items);
        queue->items = NULL;

        return 0;
    }

    /* Initialize the condition variable used by consumers. */
    InitializeConditionVariable(&queue->not_empty);

    queue->capacity = capacity;
    queue->head = 0;
    queue->tail = 0;
    queue->count = 0;
    queue->dropped_count = 0;
    queue->closed = 0;
    queue->initialized = 1;

    return 1;
}

/* Inserts a sample if space is available. */
QueueResult queue_push(
    HubQueue *queue,
    const SensorSample *sample)
{
    if (queue == NULL || sample == NULL || !queue->initialized)
    {
        return QUEUE_ERROR;
    }

    EnterCriticalSection(&queue->lock);

    /* Reject new samples after shutdown begins. */
    if (queue->closed)
    {
        LeaveCriticalSection(&queue->lock);
        return QUEUE_CLOSED;
    }

    /* Reject the newest sample if the queue is full. */
    if (queue->count == queue->capacity)
    {
        if (queue->dropped_count < UINT64_MAX)
        {
            queue->dropped_count++;
        }

        LeaveCriticalSection(&queue->lock);

        return QUEUE_FULL;
    }

    /* Insert the sample at the current tail position. */
    queue->items[queue->tail] = *sample;

    /* Move the tail position circularly. */
    queue->tail = (queue->tail + 1) % queue->capacity;

    queue->count++;

    LeaveCriticalSection(&queue->lock);

    /* Notify one consumer that a sample is available. */
    WakeConditionVariable(&queue->not_empty);

    return QUEUE_OK;
}


/* Retrieves the oldest sample, waiting up to the specified duration. */
QueueResult queue_pop_wait(
    HubQueue *queue,
    SensorSample *sample,
    DWORD timeout_ms)
{
    if (queue == NULL || sample == NULL || !queue->initialized)
    {
        return QUEUE_ERROR;
    }

    EnterCriticalSection(&queue->lock);

    /* Wait while the queue is empty and still accepting samples. */
    while (queue->count == 0 && !queue->closed)
    {
        if (!SleepConditionVariableCS(
                &queue->not_empty,
                &queue->lock,
                timeout_ms))
        {
            DWORD error = GetLastError();

            LeaveCriticalSection(&queue->lock);

            if (error == ERROR_TIMEOUT)
            {
                return QUEUE_EMPTY;
            }

            return QUEUE_ERROR;
        }
    }

    /* Return when the queue is closed and no samples remain. */
    if (queue->count == 0 && queue->closed)
    {
        LeaveCriticalSection(&queue->lock);
        return QUEUE_CLOSED;
    }

    /* Copy the oldest sample. */
    *sample = queue->items[queue->head];

    queue->head = (queue->head + 1) % queue->capacity;
    queue->count--;

    LeaveCriticalSection(&queue->lock);

    return QUEUE_OK;
}

/* Retrieves the oldest sample without a waiting timeout. */
QueueResult queue_pop(
    HubQueue *queue,
    SensorSample *sample)
{
    return queue_pop_wait(queue, sample, INFINITE);
}


/* Prevents future insertions and wakes waiting consumers. */
void queue_close(HubQueue *queue)
{
    if (queue == NULL || !queue->initialized)
    {
        return;
    }

    EnterCriticalSection(&queue->lock);

    queue->closed = 1;

    LeaveCriticalSection(&queue->lock);

    /* Wake every consumer so it can check the closed state. */
    WakeAllConditionVariable(&queue->not_empty);
}

/* Returns queue occupancy and dropped-reading statistics. */
int queue_get_stats(
    HubQueue *queue,
    size_t *count,
    uint64_t *dropped_count)
{
    if (queue == NULL ||
        count == NULL ||
        dropped_count == NULL ||
        !queue->initialized)
    {
        return 0;
    }

    EnterCriticalSection(&queue->lock);

    *count = queue->count;
    *dropped_count = queue->dropped_count;

    LeaveCriticalSection(&queue->lock);

    return 1;
}

/* Releases the queue after all worker threads have stopped. */
void queue_destroy(HubQueue *queue)
{
    if (queue == NULL || !queue->initialized)
    {
        return;
    }

    /*
     * The caller must close the queue and join all users first.
     * No thread may access the queue during destruction.
     */

    DeleteCriticalSection(&queue->lock);

    free(queue->items);

    memset(queue, 0, sizeof(*queue));
}
