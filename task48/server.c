
/*
    File: server.c

    Purpose:
    TCP Echo Server.

    Build command (run from the Developer Command Prompt):

    cl /nologo /W4 /std:c17 /TC server.c /Fe:server.exe

    Winsock library:
    Ws2_32.lib
*/

#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "common.h"

#pragma comment(lib, "Ws2_32.lib")


int main(void)
{
    WSADATA wsaData;

    SOCKET serverSocket = INVALID_SOCKET;
    SOCKET clientSocket = INVALID_SOCKET;

    struct sockaddr_in serverAddress;

    char messageBuffer[MAX_MESSAGE_SIZE + 1];

    uint32_t networkLength;
    uint32_t messageLength;

    int startupResult;
    int result;

    int winsockInitialized = 0;

    /* -----------------------------------------------------
       1. Initialize Winsock
       ----------------------------------------------------- */

    startupResult = WSAStartup(
        MAKEWORD(2, 2),     /* Request Winsock version 2.2. */
        &wsaData            /* Receive Winsock implementation details. */
    );

    if (startupResult != 0)
    {
        printf("WSAStartup failed. Error: %d\n", startupResult);
        goto cleanup;
    }

    winsockInitialized = 1;

    printf("Winsock initialized successfully.\n");


    /* -----------------------------------------------------
       2. Create TCP socket
       ----------------------------------------------------- */

    serverSocket = socket(
        AF_INET,            /* Use IPv4 addressing. */
        SOCK_STREAM,        /* Use a connection-oriented byte stream. */
        IPPROTO_TCP         /* Use the TCP protocol. */
    );

    if (serverSocket == INVALID_SOCKET)
    {
        printf("socket() failed. Error: %d\n", WSAGetLastError());
        goto cleanup;
    }

    printf("TCP socket created.\n");


    /* -----------------------------------------------------
       3. Configure server address
       ----------------------------------------------------- */

    memset(
        &serverAddress,     /* Structure to initialize. */
        0,                  /* Fill all bytes with zero. */
        sizeof(serverAddress) /* Number of bytes to initialize. */
    );

    serverAddress.sin_family = AF_INET;

    serverAddress.sin_port = htons(SERVER_PORT);

    serverAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);


    /* -----------------------------------------------------
       4. Bind socket to IP address and port
       ----------------------------------------------------- */

    result = bind(
        serverSocket,                       /* Socket to bind. */
        (struct sockaddr *)&serverAddress,  /* Local IP and port. */
        sizeof(serverAddress)               /* Size of address structure. */
    );

    if (result == SOCKET_ERROR)
    {
        int errorCode = WSAGetLastError();

        if (errorCode == WSAEADDRINUSE)
        {
            printf("ERROR: Port %hu is already in use.\n",
                   SERVER_PORT);
        }
        else
        {
            printf("bind() failed. Error: %d\n", errorCode);
        }

        goto cleanup;
    }

    printf("Socket bound to %s:%hu\n", SERVER_IP, SERVER_PORT);


    /* -----------------------------------------------------
       5. Start listening for incoming connections
       ----------------------------------------------------- */

    result = listen(
        serverSocket,       /* Socket that should listen. */
        SOMAXCONN           /* Allow the maximum supported pending queue. */
    );

    if (result == SOCKET_ERROR)
    {
        printf("listen() failed. Error: %d\n", WSAGetLastError());
        goto cleanup;
    }

    printf("Server is listening...\n");


    /* -----------------------------------------------------
       6. Accept one client connection
       ----------------------------------------------------- */

    clientSocket = accept(
        serverSocket,       /* Listening socket. */
        NULL,               /* We do not need the client's IP address. */
        NULL                /* We do not need the address length. */
    );

    if (clientSocket == INVALID_SOCKET)
    {
        printf("accept() failed. Error: %d\n", WSAGetLastError());
        goto cleanup;
    }

    printf("Client connected successfully.\n");


    /* -----------------------------------------------------
       7. Receive the 4-byte message-length header
       ----------------------------------------------------- */

    result = RecvAll(
        clientSocket,               /* Connected client socket. */
        (char *)&networkLength,     /* Memory for the 4-byte header. */
        HEADER_SIZE                 /* Receive exactly 4 bytes. */
    );

    if (result == 0)
    {
        printf("Client closed connection before sending header.\n");
        goto cleanup;
    }

    if (result == -1)
    {
        printf("Header receive failed. Error: %d\n", WSAGetLastError());
        goto cleanup;
    }


    /* -----------------------------------------------------
       8. Convert and validate message length
       ----------------------------------------------------- */

    messageLength = (uint32_t)ntohl(networkLength);

    if (messageLength == 0 || messageLength > MAX_MESSAGE_SIZE)
    {
        printf("Invalid message length: %u\n",
               (unsigned int)messageLength);

        goto cleanup;
    }

    printf("Expected message size: %u bytes\n",
           (unsigned int)messageLength);


    /* -----------------------------------------------------
       9. Receive the complete message body
       ----------------------------------------------------- */

    result = RecvAll(
        clientSocket,               /* Connected client socket. */
        messageBuffer,              /* Destination message buffer. */
        (int)messageLength          /* Exact number of message bytes. */
    );

    if (result == 0)
    {
        printf("Client disconnected before sending complete message.\n");
        goto cleanup;
    }

    if (result == -1)
    {
        printf("Message receive failed. Error: %d\n", WSAGetLastError());
        goto cleanup;
    }

    /* Add string terminator for safe console display. */
    messageBuffer[messageLength] = '\0';

    printf("\nReceived message: %s\n", messageBuffer);


    /* -----------------------------------------------------
       10. Echo the original length header
       ----------------------------------------------------- */

    result = SendAll(
        clientSocket,               /* Connected client socket. */
        (const char *)&networkLength, /* Original network-order header. */
        HEADER_SIZE                 /* Send exactly 4 bytes. */
    );

    if (result == 0)
    {
        printf("Client disconnected while receiving echo header.\n");
        goto cleanup;
    }

    if (result == -1)
    {
        printf("Header send failed. Error: %d\n", WSAGetLastError());
        goto cleanup;
    }


    /* -----------------------------------------------------
       11. Echo the complete message body
       ----------------------------------------------------- */

    result = SendAll(
        clientSocket,               /* Connected client socket. */
        messageBuffer,              /* Original received message. */
        (int)messageLength          /* Number of message bytes to echo. */
    );

    if (result == 0)
    {
        printf("Client disconnected while receiving echo message.\n");
        goto cleanup;
    }

    if (result == -1)
    {
        printf("Message send failed. Error: %d\n", WSAGetLastError());
        goto cleanup;
    }

    printf("Echo sent successfully.\n");


    /* -----------------------------------------------------
       12. Cleanup resources
       ----------------------------------------------------- */

cleanup:

    if (clientSocket != INVALID_SOCKET)
    {
        closesocket(clientSocket);
        clientSocket = INVALID_SOCKET;

        printf("Client socket closed.\n");
    }

    if (serverSocket != INVALID_SOCKET)
    {
        closesocket(serverSocket);
        serverSocket = INVALID_SOCKET;

        printf("Server socket closed.\n");
    }

    if (winsockInitialized)
    {
        WSACleanup();
        printf("Winsock cleanup completed.\n");
    }

    return 0;
}
