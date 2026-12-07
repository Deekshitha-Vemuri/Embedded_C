
/*
    Program: UDP Telemetry Listener

    Build command (MSVC):
    cl /nologo /W4 /std:c17 /TC udp_listener.c /link Ws2_32.lib

    Purpose:
    1. Initialize Winsock.
    2. Create a UDP socket.
    3. Bind the socket to localhost and port 9001.
    4. Receive UDP telemetry packets.
    5. Validate packet size and temperature.
    6. Decode sequence number and temperature.
    7. Track missing, duplicate and reordered packets.
    8. Close the socket and release Winsock.
*/

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "config.h"

// Link the Winsock library
#pragma comment(lib, "Ws2_32.lib")

// Keep the last 64 sequence numbers to identify duplicates
#define HISTORY_SIZE 64

// Store information about received sequence numbers
typedef struct
{
    uint32_t sequence;
    int valid;

} SequenceEntry;


// -----------------------------------------
// Function: DecodeTelemetry
// -----------------------------------------
// Extract sequence number and temperature
// from the received 8-byte packet.

int DecodeTelemetry(
    const char *buffer,
    int bytesReceived,
    uint32_t *sequence,
    int32_t *temperatureTenths
)
{
    // Check whether the packet has exactly 8 bytes
    if (bytesReceived != PACKET_SIZE)
    {
        printf("[ERROR] Invalid packet size: %d bytes\n",
               bytesReceived);

        return 0;
    }

    uint32_t networkSequence;
    uint32_t networkTemperature;

    // Copy the first 4 bytes into the sequence variable
    memcpy(
        &networkSequence,  // Destination variable
        buffer,            // Source: first byte of packet
        sizeof(networkSequence)
    );

    // Copy the next 4 bytes into the temperature variable
    memcpy(
        &networkTemperature, // Destination variable
        buffer + 4,           // Source: packet starting at byte 4
        sizeof(networkTemperature)
    );

    // Convert sequence number to host byte order
    *sequence = ntohl(
        networkSequence
    );

    // Convert temperature to host byte order
    *temperatureTenths = (int32_t)ntohl(
        networkTemperature
    );

    return 1;
}


// -----------------------------------------
// Function: ValidateTelemetry
// -----------------------------------------
// Check whether the received temperature
// is within the allowed range.

int ValidateTelemetry(int32_t temperatureTenths)
{
    if (temperatureTenths < MIN_TEMPERATURE ||
        temperatureTenths > MAX_TEMPERATURE)
    {
        printf("[ERROR] Temperature outside allowed range: %d\n",
               (int)temperatureTenths);

        return 0;
    }

    return 1;
}


// -----------------------------------------
// Function: UpdateSequenceStats
// -----------------------------------------
// Track missing, duplicate and reordered packets.
//
// This uses a simple recent-sequence history.
// The missing count represents sequence gaps observed
// when newer packets arrive. Late packets do not
// automatically reduce that count.

void UpdateSequenceStats(
    uint32_t sequence,
    uint32_t *highestSequence,
    uint32_t *missedCount,
    uint32_t *duplicateCount,
    uint32_t *reorderedCount,
    SequenceEntry history[HISTORY_SIZE],
    unsigned int *historyIndex,
    int *hasReceivedPacket
)
{
    // Check recent history for an exact duplicate
    for (int i = 0; i < HISTORY_SIZE; i++)
    {
        if (history[i].valid &&
            history[i].sequence == sequence)
        {
            (*duplicateCount)++;

            printf("[DUPLICATE] Sequence: %u\n",
                   (unsigned int)sequence);

            return;
        }
    }

    // First valid packet
    if (!(*hasReceivedPacket))
    {
        *highestSequence = sequence;
        *hasReceivedPacket = 1;
    }
    else if (sequence > *highestSequence)
    {
        // Calculate how many sequence positions were skipped
        if (sequence > *highestSequence + 1)
        {
            uint32_t gap = sequence - *highestSequence - 1;

            *missedCount += gap;

            printf("[GAP] Missing sequence positions: %u\n",
                   (unsigned int)gap);
        }

        // Update the highest received sequence
        *highestSequence = sequence;
    }
    else
    {
        // An older sequence arrived after a newer sequence
        (*reorderedCount)++;

        printf("[REORDERED] Older sequence received: %u\n",
               (unsigned int)sequence);
    }

    // Store the received sequence in the history
    history[*historyIndex].sequence = sequence;
    history[*historyIndex].valid = 1;

    // Move to the next history position
    *historyIndex = (*historyIndex + 1) % HISTORY_SIZE;
}


// -----------------------------------------
// Function: ConfigureAndBind
// -----------------------------------------
// Configure the listener address and bind
// the UDP socket to localhost and the configured port.

int ConfigureAndBind(SOCKET listenerSocket)
{
    struct sockaddr_in serverAddress;

    // Clear the address structure
    memset(
        &serverAddress,       // Address structure to clear
        0,                    // Fill with zero
        sizeof(serverAddress) // Number of bytes to clear
    );

    // Configure IPv4 address family
    serverAddress.sin_family = AF_INET;

    // Configure UDP port in network byte order
    serverAddress.sin_port = htons(
        SERVER_PORT
    );

    // Convert localhost IP address into binary form
    int addressResult = InetPtonA(
        AF_INET,                    // Use IPv4
        SERVER_IP,                  // Local IP address as text
        &serverAddress.sin_addr     // Store converted IP here
    );

    if (addressResult != 1)
    {
        if (addressResult == 0)
        {
            printf("Invalid listener IP address.\n");
        }
        else
        {
            printf("IP conversion failed: %d\n",
                   WSAGetLastError());
        }

        return 0;
    }

    // Bind the socket to the configured local address and port
    int bindResult = bind(
        listenerSocket,                    // UDP socket to bind
        (struct sockaddr *)&serverAddress, // Local address and port
        sizeof(serverAddress)              // Size of address structure
    );

    if (bindResult == SOCKET_ERROR)
    {
        printf("Socket binding failed: %d\n", WSAGetLastError());
        return 0;
    }

    printf("Listener bound to %s:%d\n",
           SERVER_IP, SERVER_PORT);

    return 1;
}


// -----------------------------------------
// Main function
// -----------------------------------------

int main(void)
{
    WSADATA wsaData;

    SOCKET listenerSocket = INVALID_SOCKET;

    char buffer[PACKET_SIZE];

    struct sockaddr_in senderAddress;

    int senderLength;

    uint32_t highestSequence = 0;
    uint32_t missedCount = 0;
    uint32_t duplicateCount = 0;
    uint32_t reorderedCount = 0;

    int hasReceivedPacket = 0;

    SequenceEntry history[HISTORY_SIZE] = { 0 };

    unsigned int historyIndex = 0;

    int result = 1;


    // -----------------------------------------
    // Step 1: Initialize Winsock
    // -----------------------------------------

    int startupResult = WSAStartup(
        MAKEWORD(2, 2),  // Request Winsock version 2.2
        &wsaData         // Store Winsock information here
    );

    if (startupResult != 0)
    {
        printf("Winsock initialization failed: %d\n",
               startupResult);

        return 1;
    }

    printf("Winsock initialized successfully.\n");


    // -----------------------------------------
    // Step 2: Create UDP socket
    // -----------------------------------------

    listenerSocket = socket(
        AF_INET,        // Use IPv4 addressing
        SOCK_DGRAM,     // Create UDP datagram socket
        IPPROTO_UDP     // Use UDP protocol
    );

    if (listenerSocket == INVALID_SOCKET)
    {
        printf("Socket creation failed: %d\n", WSAGetLastError());
        goto cleanup;
    }

    printf("UDP listener socket created successfully.\n");


    // -----------------------------------------
    // Step 3: Configure and bind listener
    // -----------------------------------------

    if (!ConfigureAndBind(listenerSocket))
    {
        goto cleanup;
    }


    // -----------------------------------------
    // Step 4: Receive telemetry packets
    // -----------------------------------------

    printf("\nWaiting for telemetry packets...\n");
    printf("Press Ctrl+C to stop the listener.\n\n");

    while (1)
    {
        // Reset sender address length before each receive
        senderLength = sizeof(senderAddress);

        // Clear the sender address structure
        memset(
            &senderAddress,        // Address structure to clear
            0,                     // Fill with zero
            sizeof(senderAddress)  // Number of bytes to clear
        );

        // Receive one UDP datagram
        int bytesReceived = recvfrom(
            listenerSocket,                  // Socket receiving the packet
            buffer,                          // Buffer to store received bytes
            sizeof(buffer),                  // Maximum buffer size
            0,                               // No special receive flags
            (struct sockaddr *)&senderAddress, // Store sender address
            &senderLength                    // Size of sender address structure
        );

        if (bytesReceived == SOCKET_ERROR)
        {
            int errorCode = WSAGetLastError();

            // Ignore invalid or oversized datagrams
            if (errorCode == WSAEMSGSIZE)
            {
                printf("[ERROR] Received oversized datagram.\n");
                continue;
            }

            printf("Receive failed: %d\n", errorCode);
            goto cleanup;
        }

        // -----------------------------------------
        // Step 5: Decode telemetry packet
        // -----------------------------------------

        uint32_t sequence;
        int32_t temperatureTenths;

        if (!DecodeTelemetry(
                buffer,                // Received packet bytes
                bytesReceived,         // Number of received bytes
                &sequence,             // Store decoded sequence here
                &temperatureTenths     // Store decoded temperature here
            ))
        {
            continue;
        }


        // -----------------------------------------
        // Step 6: Validate temperature
        // -----------------------------------------

        if (!ValidateTelemetry(temperatureTenths))
        {
            continue;
        }


        // -----------------------------------------
        // Step 7: Update sequence statistics
        // -----------------------------------------

        UpdateSequenceStats(
            sequence,          // Sequence number received
            &highestSequence,  // Highest sequence received so far
            &missedCount,      // Total observed missing positions
            &duplicateCount,   // Duplicate packet count
            &reorderedCount,   // Reordered packet count
            history,           // Recent sequence history
            &historyIndex,     // Next history position
            &hasReceivedPacket // Whether a packet was received before
        );


        // -----------------------------------------
        // Step 8: Display received telemetry
        // -----------------------------------------

        double temperature = temperatureTenths / 10.0;

        char senderIP[INET_ADDRSTRLEN];

        if (InetNtopA(
                AF_INET,                 // Address family: IPv4
                &senderAddress.sin_addr, // Sender IP in binary form
                senderIP,                // Buffer for readable IP
                sizeof(senderIP)         // Size of output buffer
            ) == NULL)
        {
            strcpy_s(
                senderIP,                // Destination text buffer
                sizeof(senderIP),        // Destination buffer size
                "Unknown"
            );
        }

        printf(
            "[RX] Sequence: %u | Temperature: %.1f C | "
            "Sender: %s:%u | Bytes: %d\n",
            (unsigned int)sequence,
            temperature,
            senderIP,
            (unsigned int)ntohs(senderAddress.sin_port),
            bytesReceived
        );

        printf(
            "     Statistics: Missing=%u | Duplicate=%u | Reordered=%u\n\n",
            (unsigned int)missedCount,
            (unsigned int)duplicateCount,
            (unsigned int)reorderedCount
        );
    }


    // -----------------------------------------
    // Step 9: Resource cleanup
    // -----------------------------------------

cleanup:

    // Close the UDP socket if it was created
    if (listenerSocket != INVALID_SOCKET)
    {
        if (closesocket(listenerSocket) == SOCKET_ERROR)
        {
            printf("Socket closing failed: %d\n", WSAGetLastError());
        }
        else
        {
            printf("UDP listener socket closed successfully.\n");
        }

        listenerSocket = INVALID_SOCKET;
    }

    // Release Winsock resources
    if (WSACleanup() == SOCKET_ERROR)
    {
        printf("Winsock cleanup failed: %d\n", WSAGetLastError());
    }
    else
    {
        printf("Winsock cleanup completed.\n");
    }

    return result;
}
