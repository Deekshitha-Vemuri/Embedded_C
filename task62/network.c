
#include "network.h"

#include <limits.h>
#include <string.h>
#define NETWORK_RECEIVE_POLL_MS 500
/* Initializes Winsock and the synchronization lock for sending. */
int network_init(NetworkConnection *connection)
{
    WSADATA wsa_data;
    int result;

    if (connection == NULL ||
        connection->winsock_started ||
        connection->send_lock_initialized)
    {
        return 0;
    }

    connection->socket = INVALID_SOCKET;
    connection->last_error = 0;

    /* Initialize the Winsock library using version 2.2. */
    result = WSAStartup(MAKEWORD(2, 2), &wsa_data);

    if (result != 0)
    {
        connection->last_error = result;
        return 0;
    }

    connection->winsock_started = 1;

    /* Protect messages sent by multiple application threads. */
    if (!InitializeCriticalSectionEx(
            &connection->send_lock, 0, 0))
    {
        connection->last_error = (int)GetLastError();

        WSACleanup();
        connection->winsock_started = 0;

        return 0;
    }

    connection->send_lock_initialized = 1;

    return 1;
}

/* Establishes a TCP connection to the configured receiver. */
int network_connect(
    NetworkConnection *connection,
    const char *target_ip,
    unsigned short target_port)
{
    struct sockaddr_in server_address;
    SOCKET client_socket;
    int address_result;

    if (connection == NULL ||
        target_ip == NULL ||
        !connection->winsock_started ||
        connection->socket != INVALID_SOCKET ||
        target_port == 0)
    {
        return 0;
    }

    memset(&server_address, 0, sizeof(server_address));

    server_address.sin_family = AF_INET;
    server_address.sin_port = htons(target_port);

    /* Convert the configured IPv4 text into binary form. */
    address_result = InetPtonA(
        AF_INET,
        target_ip,
        &server_address.sin_addr
    );

    if (address_result != 1)
    {
        connection->last_error =
            (address_result == 0) ? WSAEINVAL : WSAGetLastError();

        return 0;
    }

    /* Create an IPv4 TCP socket. */
    client_socket = socket(
        AF_INET,
        SOCK_STREAM,
        IPPROTO_TCP
    );

    if (client_socket == INVALID_SOCKET)
    {
        connection->last_error = WSAGetLastError();
        return 0;
    }

    /* Connect to the configured receiver. */
    if (connect(
            client_socket,
            (struct sockaddr *)&server_address,
            sizeof(server_address)) == SOCKET_ERROR)
    {
        connection->last_error = WSAGetLastError();

        closesocket(client_socket);

        return 0;
    }

    connection->socket = client_socket;
    connection->connected = 1;

    return 1;
}

/* Sends a complete message even when send() transmits partial data. */
int network_send_all(
    NetworkConnection *connection,
    const char *data,
    size_t length)
{
    size_t total_sent = 0;
    int success = 1;

    if (connection == NULL ||
        data == NULL ||
        !connection->connected ||
        !connection->send_lock_initialized ||
        length > INT_MAX)
    {
        return 0;
    }

    if (length == 0)
    {
        return 1;
    }

    /* Prevent simultaneous send operations from interleaving. */
    EnterCriticalSection(&connection->send_lock);

    while (total_sent < length)
    {
        int sent = send(
            connection->socket,
            data + total_sent,
            (int)(length - total_sent),
            0
        );

        if (sent == SOCKET_ERROR)
        {
            connection->last_error = WSAGetLastError();
            success = 0;
            break;
        }

        if (sent == 0)
        {
            connection->last_error = WSAECONNRESET;
            success = 0;
            break;
        }

        total_sent += (size_t)sent;
    }

    LeaveCriticalSection(&connection->send_lock);

    return success;
}


/* Waits briefly for incoming data so the worker can check shutdown. */
NetworkResult network_receive(
    NetworkConnection *connection,
    char *buffer,
    size_t buffer_size,
    size_t *bytes_received)
{
    fd_set read_set;
    struct timeval timeout;

    int ready;
    int received;

    if (connection == NULL ||
        buffer == NULL ||
        bytes_received == NULL ||
        !connection->connected ||
        buffer_size == 0 ||
        buffer_size > INT_MAX)
    {
        return NETWORK_ERROR;
    }

    *bytes_received = 0;

    /* Prepare the socket read set. */
    FD_ZERO(&read_set);
    FD_SET(connection->socket, &read_set);

    /* Wait for incoming data for at most 500 milliseconds. */
    timeout.tv_sec = 0;
    timeout.tv_usec = NETWORK_RECEIVE_POLL_MS * 1000;

    ready = select(
        0,
        &read_set,
        NULL,
        NULL,
        &timeout
    );

    if (ready == 0)
    {
        return NETWORK_TIMEOUT;
    }

    if (ready == SOCKET_ERROR)
    {
        connection->last_error = WSAGetLastError();
        return NETWORK_ERROR;
    }

    /* Receive only after select reports the socket as readable. */
    received = recv(
        connection->socket,
        buffer,
        (int)buffer_size,
        0
    );

    if (received > 0)
    {
        *bytes_received = (size_t)received;
        return NETWORK_DATA;
    }

    if (received == 0)
    {
        return NETWORK_CLOSED;
    }

    connection->last_error = WSAGetLastError();

    return NETWORK_ERROR;
}




/* Releases the connected TCP socket. */
int network_close(NetworkConnection *connection)
{
    if (connection == NULL)
    {
        return 0;
    }

    if (connection->socket == INVALID_SOCKET)
    {
        return 1;
    }

    if (closesocket(connection->socket) == SOCKET_ERROR)
    {
        connection->last_error = WSAGetLastError();
        return 0;
    }

    connection->socket = INVALID_SOCKET;
    connection->connected = 0;

    return 1;
}

/* Releases synchronization and Winsock resources. */
int network_destroy(NetworkConnection *connection)
{
    if (connection == NULL ||
        connection->socket != INVALID_SOCKET)
    {
        return 0;
    }

    /* Delete the send lock after all network threads have stopped. */
    if (connection->send_lock_initialized)
    {
        DeleteCriticalSection(&connection->send_lock);
        connection->send_lock_initialized = 0;
    }

    /* Release Winsock after all sockets have been closed. */
    if (connection->winsock_started)
    {
        if (WSACleanup() == SOCKET_ERROR)
        {
            connection->last_error = WSAGetLastError();
            return 0;
        }

        connection->winsock_started = 0;
    }

    return 1;
}
/* Disables further TCP sending after the telemetry worker finishes. */
int network_finish_sending(NetworkConnection *connection)
{
    if (connection == NULL ||
        !connection->connected)
    {
        return 0;
    }

    if (shutdown(connection->socket, SD_SEND) == SOCKET_ERROR)
    {
        connection->last_error = WSAGetLastError();
        return 0;
    }

    return 1;
}