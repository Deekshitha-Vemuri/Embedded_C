
#ifndef QUEUE_H
#define QUEUE_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <stddef.h>
#include <stdint.h>

#include "sensor.h"

/* Describes the result of a queue operation. */
typedef enum
{
    QUEUE_ERROR = -1,
    QUEUE_CLOSED = 0,
    QUEUE_OK = 1,
    QUEUE_FULL = 2,
    QUEUE_EMPTY = 3

} QueueResult;

/* Stores sensor samples in a synchronized circular buffer. */
typedef struct
{
    SensorSample *items;

    size_t capacity;
    size_t head;
    size_t tail;
    size_t count;

    uint64_t dropped_count;

    int closed;
    int initialized;

    CRITICAL_SECTION lock;
    CONDITION_VARIABLE not_empty;

} HubQueue;

/* Initializes the bounded queue with the given capacity. */
int queue_init(HubQueue *queue, size_t capacity);

/* Inserts a sample without waiting when the queue is full. */
QueueResult queue_push(
    HubQueue *queue,
    const SensorSample *sample
);

/* Retrieves the oldest sample, waiting while the queue is empty. */
QueueResult queue_pop(
    HubQueue *queue,
    SensorSample *sample
);
/* Waits for a sample up to the specified timeout. */
QueueResult queue_pop_wait(
    HubQueue *queue,
    SensorSample *sample,
    DWORD timeout_ms
);

/* Closes the queue and wakes waiting consumers. */
void queue_close(HubQueue *queue);

/* Retrieves queue occupancy and dropped-reading count safely. */
int queue_get_stats(
    HubQueue *queue,
    size_t *count,
    uint64_t *dropped_count
);

/* Releases queue memory and synchronization resources. */
void queue_destroy(HubQueue *queue);

#endif
