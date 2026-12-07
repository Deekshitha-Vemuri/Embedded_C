
/*
    File: client.c

    Purpose:
    TCP Echo Client.

    Build command (run from the Developer Command Prompt):

    cl /nologo /W4 /std:c17 /TC client.c /Fe:client.exe

    Winsock library:
    Ws2_32.lib
*/

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "common.h"

#pragma comment(lib, "Ws2_32.lib")


int main(void)
{
    WSADATA wsaData;

    SOCKET clientSocket = INVALID_SOCKET;

    struct sockaddr_in serverAddress;

    char messageBuffer[MAX_MESSAGE_SIZE + 2];
    char echoBuffer[MAX_MESSAGE_SIZE + 1];

    uint32_t networkLength;
    uint32_t echoedNetworkLength;
    uint32_t echoedMessageLength;

    int messageLength;
    int result;
    int startupResult;

    int winsockInitialized = 0;

    DWORD timeoutMs = RECEIVE_TIMEOUT_MS;

    LARGE_INTEGER frequency;
    LARGE_INTEGER startTime;
    LARGE_INTEGER endTime;

    double rttMs;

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

    clientSocket = socket(
        AF_INET,            /* Use IPv4 addressing. */
        SOCK_STREAM,        /* Use a connection-oriented byte stream. */
        IPPROTO_TCP         /* Use the TCP protocol. */
    );

    if (clientSocket == INVALID_SOCKET)
    {
        printf("socket() failed. Error: %d\n", WSAGetLastError());
        goto cleanup;
    }

    printf("TCP socket created.\n");


    /* -----------------------------------------------------
       3. Configure receive timeout
       ----------------------------------------------------- */

    result = setsockopt(
        clientSocket,                   /* Socket to configure. */
        SOL_SOCKET,                     /* Configure a socket-level option. */
        SO_RCVTIMEO,                    /* Set the receive timeout. */
        (const char *)&timeoutMs,       /* Address of timeout value in ms. */
        sizeof(timeoutMs)               /* Size of the timeout value. */
    );

    if (result == SOCKET_ERROR)
    {
        printf("setsockopt() failed. Error: %d\n", WSAGetLastError());
        goto cleanup;
    }

    printf("Receive timeout configured: %lu ms\n",
           (unsigned long)timeoutMs);


    /* -----------------------------------------------------
       4. Configure server address
       ----------------------------------------------------- */

    memset(
        &serverAddress,     /* Structure to initialize. */
        0,                  /* Fill all bytes with zero. */
        sizeof(serverAddress) /* Number of bytes to initialize. */
    );

    serverAddress.sin_family = AF_INET;

    serverAddress.sin_port = htons(SERVER_PORT);

    result = InetPtonA(
        AF_INET,                    /* Address format is IPv4. */
        SERVER_IP,                  /* Server IP in readable text form. */
        &serverAddress.sin_addr     /* Store converted binary IP here. */
    );

    if (result != 1)
    {
        printf("InetPtonA() failed or returned an invalid address.\n");
        goto cleanup;
    }


    /* -----------------------------------------------------
       5. Connect to the server
       ----------------------------------------------------- */

    result = connect(
        clientSocket,                       /* Client socket. */
        (struct sockaddr *)&serverAddress,  /* Server IP and port. */
        sizeof(serverAddress)               /* Size of server address. */
    );

    if (result == SOCKET_ERROR)
    {
        int errorCode = WSAGetLastError();

        if (errorCode == WSAECONNREFUSED)
        {
            printf("ERROR: Server is not running on %s:%hu\n",
                   SERVER_IP, SERVER_PORT);
        }
        else
        {
            printf("connect() failed. Error: %d\n", errorCode);
        }

        goto cleanup;
    }

    printf("Connected to server %s:%hu\n", SERVER_IP, SERVER_PORT);


    /* -----------------------------------------------------
       6. Read message from user
       ----------------------------------------------------- */

    printf("\nEnter message: ");

    if (fgets(messageBuffer, sizeof(messageBuffer), stdin) == NULL)
    {
        printf("Failed to read user input.\n");
        goto cleanup;
    }

    /*
       Remove the newline character if fgets() read one.
       The buffer has extra space to distinguish an
       oversized line from a valid maximum-length message.
    */

    size_t inputLength = strcspn(messageBuffer, "\r\n");

    if (messageBuffer[inputLength] == '\r' ||
        messageBuffer[inputLength] == '\n')
    {
        messageBuffer[inputLength] = '\0';
    }
    else if (!feof(stdin))
    {
        /*
           Input did not fit in the buffer.
           Reject it and discard the remaining input line.
        */

        int character;

        while ((character = getchar()) != '\n' &&
               character != EOF)
        {
            /* Discard extra input characters. */
        }

        printf("ERROR: Message is too long.\n");
        goto cleanup;
    }

    messageLength = (int)strlen(messageBuffer);

    if (messageLength == 0)
    {
        printf("ERROR: Empty messages are not allowed.\n");
        goto cleanup;
    }

    if (messageLength > MAX_MESSAGE_SIZE)
    {
        printf("ERROR: Message exceeds maximum size.\n");
        goto cleanup;
    }

    printf("Message length: %d bytes\n", messageLength);


    /* -----------------------------------------------------
       7. Convert message length to network byte order
       ----------------------------------------------------- */

    networkLength = htonl((uint32_t)messageLength);


    /* -----------------------------------------------------
       8. Get performance counter frequency
       ----------------------------------------------------- */

    if (!QueryPerformanceFrequency(&frequency))
    {
        printf("QueryPerformanceFrequency() failed.\n");
        goto cleanup;
    }


    /* -----------------------------------------------------
       9. Record start time before sending
       ----------------------------------------------------- */

    if (!QueryPerformanceCounter(&startTime))
    {
        printf("Failed to record start time.\n");
        goto cleanup;
    }


    /* -----------------------------------------------------
       10. Send the 4-byte message-length header
       ----------------------------------------------------- */

    result = SendAll(
        clientSocket,               /* Connected server socket. */
        (const char *)&networkLength, /* Address of 4-byte header. */
        HEADER_SIZE                 /* Send exactly 4 bytes. */
    );

    if (result == 0)
    {
        printf("Server closed connection while sending header.\n");
        goto cleanup;
    }

    if (result == -1)
    {
        printf("Header send failed. Error: %d\n", WSAGetLastError());
        goto cleanup;
    }


    /* -----------------------------------------------------
       11. Send the complete message body
       ----------------------------------------------------- */

    result = SendAll(
        clientSocket,               /* Connected server socket. */
        messageBuffer,              /* Address of message data. */
        messageLength               /* Number of message bytes. */
    );

    if (result == 0)
    {
        printf("Server closed connection while sending message.\n");
        goto cleanup;
    }

    if (result == -1)
    {
        printf("Message send failed. Error: %d\n", WSAGetLastError());
        goto cleanup;
    }

    printf("\nSent: %s\n", messageBuffer);


    /* -----------------------------------------------------
       12. Receive the echoed 4-byte length header
       ----------------------------------------------------- */

    result = RecvAll(
        clientSocket,                       /* Connected server socket. */
        (char *)&echoedNetworkLength,       /* Memory for received header. */
        HEADER_SIZE                         /* Receive exactly 4 bytes. */
    );

    if (result == 0)
    {
        printf("Server disconnected before sending echo header.\n");
        goto cleanup;
    }

    if (result == -1)
    {
        printf("Echo header receive failed. Error: %d\n",
               WSAGetLastError());
        goto cleanup;
    }


    /* -----------------------------------------------------
       13. Convert and validate echoed message length
       ----------------------------------------------------- */

    echoedMessageLength =
        (uint32_t)ntohl(echoedNetworkLength);

    if (echoedMessageLength == 0 ||
        echoedMessageLength > MAX_MESSAGE_SIZE)
    {
        printf("ERROR: Invalid echoed message length: %u\n",
               (unsigned int)echoedMessageLength);

        goto cleanup;
    }

    if (echoedMessageLength != (uint32_t)messageLength)
    {
        printf("ERROR: Echoed message length does not match.\n");
        goto cleanup;
    }


    /* -----------------------------------------------------
       14. Receive the complete echoed message body
       ----------------------------------------------------- */

    result = RecvAll(
        clientSocket,                       /* Connected server socket. */
        echoBuffer,                          /* Destination for echo data. */
        (int)echoedMessageLength             /* Exact number of bytes. */
    );

    if (result == 0)
    {
        printf("Server disconnected before completing echo.\n");
        goto cleanup;
    }

    if (result == -1)
    {
        printf("Echo receive failed. Error: %d\n", WSAGetLastError());
        goto cleanup;
    }

    /* Add string terminator for safe console display. */
    echoBuffer[echoedMessageLength] = '\0';


    /* -----------------------------------------------------
       15. Record end time after receiving complete echo
       ----------------------------------------------------- */

    if (!QueryPerformanceCounter(&endTime))
    {
        printf("Failed to record end time.\n");
        goto cleanup;
    }


    /* -----------------------------------------------------
       16. Calculate RTT in milliseconds
       ----------------------------------------------------- */

    rttMs =
        ((double)(endTime.QuadPart - startTime.QuadPart) * 1000.0)
        / (double)frequency.QuadPart;


    /* -----------------------------------------------------
       17. Display result
       ----------------------------------------------------- */

    printf("Received: %s\n", echoBuffer);

    printf("RTT: %.3f ms\n", rttMs);


    /* -----------------------------------------------------
       18. Cleanup resources
       ----------------------------------------------------- */

cleanup:

    if (clientSocket != INVALID_SOCKET)
    {
        closesocket(clientSocket);
        clientSocket = INVALID_SOCKET;

        printf("Client socket closed.\n");
    }

    if (winsockInitialized)
    {
        WSACleanup();
        printf("Winsock cleanup completed.\n");
    }

    return 0;
}
