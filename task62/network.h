
#ifndef NETWORK_H
#define NETWORK_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <stddef.h>

/* Describes the result of a network receive operation. */
typedef enum
{
    NETWORK_ERROR = -1,
    NETWORK_CLOSED = 0,
    NETWORK_DATA = 1,
     NETWORK_TIMEOUT = 2

} NetworkResult;

/* Stores the TCP connection and its synchronization resource. */
typedef struct
{
    SOCKET socket;

    CRITICAL_SECTION send_lock;

    int winsock_started;
    int send_lock_initialized;
    int connected;

    int last_error;

} NetworkConnection;

/* Initializes Winsock and the send lock. */
int network_init(NetworkConnection *connection);

/* Connects to the configured IPv4 address and TCP port. */
int network_connect(
    NetworkConnection *connection,
    const char *target_ip,
    unsigned short target_port
);

/* Sends all requested bytes, handling partial sends. */
int network_send_all(
    NetworkConnection *connection,
    const char *data,
    size_t length
);

/* Receives bytes from the established TCP connection. */
NetworkResult network_receive(
    NetworkConnection *connection,
    char *buffer,
    size_t buffer_size,
    size_t *bytes_received
);
/* Disables receiving and wakes a blocked receiver thread. */
int network_stop_receiving(NetworkConnection *connection);

/* Disables sending after the telemetry worker has finished. */
int network_finish_sending(NetworkConnection *connection);

/* Closes the TCP socket after all socket users have stopped. */
int network_close(NetworkConnection *connection);

/* Releases Winsock and the send synchronization resource. */
int network_destroy(NetworkConnection *connection);

#endif
