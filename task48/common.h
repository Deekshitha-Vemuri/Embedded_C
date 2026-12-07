
/*
    File: common.h

    Purpose:
    Shared configuration and TCP communication helper functions.

    Build commands (run from the project directory):

    Server:
    cl /nologo /W4 /std:c17 /TC server.c /Fe:server.exe

    Client:
    cl /nologo /W4 /std:c17 /TC client.c /Fe:client.exe

    Both programs link with Ws2_32.lib.
*/

#ifndef COMMON_H
#define COMMON_H

#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdint.h>
#include <stdio.h>

/* ---------------------------------------------------------
   Configuration constants
   --------------------------------------------------------- */

/* Server IP address: localhost means this same computer. */
static const char SERVER_IP[] = "127.0.0.1";

/* Server TCP port number. */
static const unsigned short SERVER_PORT = 9000;

/* Maximum message body size in bytes. */
#define MAX_MESSAGE_SIZE 1024

/* Maximum time to wait for socket receive operations. */
static const DWORD RECEIVE_TIMEOUT_MS = 5000;

/* Number of bytes used by the message-length header. */
static const int HEADER_SIZE = sizeof(uint32_t);


/* ---------------------------------------------------------
   Function: SendAll

   Purpose:
   Sends all requested bytes, even if send() transmits
   only a portion of the data during one call.

   Parameters:
   socketHandle - Connected socket used for sending.
   buffer       - Address of the data to send.
   length       - Total number of bytes to send.

   Return:
    1  = All bytes sent successfully.
    0  = Connection closed before completion.
   -1  = Sending error.
   --------------------------------------------------------- */

static int SendAll(
    SOCKET socketHandle,    /* Connected socket. */
    const char *buffer,     /* Data that must be sent. */
    int length              /* Total number of bytes. */
)
{
    int totalSent = 0;

    while (totalSent < length)
    {
        int bytesSent = send(
            socketHandle,               /* Socket used for transmission. */
            buffer + totalSent,         /* Address of remaining data. */
            length - totalSent,         /* Number of remaining bytes. */
            0                           /* No special sending flags. */
        );

        if (bytesSent == SOCKET_ERROR)
        {
            return -1;
        }

        if (bytesSent == 0)
        {
            return 0;
        }

        totalSent += bytesSent;
    }

    return 1;
}


/* ---------------------------------------------------------
   Function: RecvAll

   Purpose:
   Receives exactly the requested number of bytes.

   Parameters:
   socketHandle - Connected socket used for receiving.
   buffer       - Memory where received data is stored.
   length       - Exact number of bytes expected.

   Return:
    1  = All requested bytes received.
    0  = Connection closed before completion.
   -1  = Receiving error.
   --------------------------------------------------------- */

static int RecvAll(
    SOCKET socketHandle,    /* Connected socket. */
    char *buffer,           /* Destination memory for received data. */
    int length              /* Total number of bytes expected. */
)
{
    int totalReceived = 0;

    while (totalReceived < length)
    {
        int bytesReceived = recv(
            socketHandle,                   /* Socket used for receiving. */
            buffer + totalReceived,         /* Address of remaining buffer. */
            length - totalReceived,         /* Number of remaining bytes. */
            0                               /* No special receiving flags. */
        );

        if (bytesReceived == SOCKET_ERROR)
        {
            return -1;
        }

        if (bytesReceived == 0)
        {
            return 0;
        }

        totalReceived += bytesReceived;
    }

    return 1;
}

#endif
