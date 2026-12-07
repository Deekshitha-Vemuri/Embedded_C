
/*
    Program: UDP Telemetry Sender

    Build command (MSVC):
    cl /nologo /W4 /std:c17 /TC udp_sender.c /link Ws2_32.lib

    Purpose:
    1. Initialize Winsock.
    2. Create a UDP socket.
    3. Configure the destination IP and port.
    4. Generate telemetry readings.
    5. Encode sequence number and temperature.
    6. Send telemetry packets using sendto().
    7. Close the socket and release Winsock.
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


/*
    Function: EncodeTelemetry

    Purpose:
    Convert sequence number and temperature into an 8-byte packet.

    Packet format:
    Bytes 0-3: Sequence number
    Bytes 4-7: Temperature in tenths of a degree
*/
int EncodeTelemetry(
    uint32_t sequence,
    int32_t temperatureTenths,
    char packet[PACKET_SIZE]
)
{
    // Check whether the temperature is within the allowed range
    if (temperatureTenths < MIN_TEMPERATURE ||
        temperatureTenths > MAX_TEMPERATURE)
    {
        printf("Invalid temperature value.\n");
        return 0;
    }

    // Convert sequence number from host byte order to network byte order
    uint32_t networkSequence = htonl(
        sequence              // Sequence number to convert
    );

    // Convert temperature to network byte order
    // Cast to uint32_t to preserve its 32-bit representation
    uint32_t networkTemperature = htonl(
        (uint32_t)temperatureTenths  // Temperature value to convert
    );

    // Copy the sequence number into the first 4 bytes
    memcpy(
        packet,                 // Destination packet buffer
        &networkSequence,       // Source sequence number
        sizeof(networkSequence) // Number of bytes to copy
    );

    // Copy the temperature into the next 4 bytes
    memcpy(
        packet + 4,                  // Destination starting at byte 4
        &networkTemperature,         // Source temperature value
        sizeof(networkTemperature)   // Number of bytes to copy
    );

    return 1;
}


int main(void)
{
    WSADATA wsaData;

    SOCKET senderSocket = INVALID_SOCKET;

    struct sockaddr_in destinationAddress;

    char packet[PACKET_SIZE];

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
        printf("Winsock initialization failed: %d\n", startupResult);
        return 1;
    }

    printf("Winsock initialized successfully.\n");


    // -----------------------------------------
    // Step 2: Create UDP socket
    // -----------------------------------------

    senderSocket = socket(
        AF_INET,        // Use IPv4 addressing
        SOCK_DGRAM,     // Create a UDP datagram socket
        IPPROTO_UDP     // Use the UDP protocol
    );

    if (senderSocket == INVALID_SOCKET)
    {
        printf("Socket creation failed: %d\n", WSAGetLastError());
        goto cleanup;
    }

    printf("UDP socket created successfully.\n");


    // -----------------------------------------
    // Step 3: Configure destination address
    // -----------------------------------------

    memset(
        &destinationAddress,          // Structure to initialize
        0,                            // Fill all bytes with zero
        sizeof(destinationAddress)   // Size of the structure
    );

    destinationAddress.sin_family = AF_INET;

    destinationAddress.sin_port = htons(
        SERVER_PORT                   // Convert UDP port to network byte order
    );

    int addressResult = InetPtonA(
        AF_INET,                      // Address family: IPv4
        SERVER_IP,                    // Destination IP address as text
        &destinationAddress.sin_addr  // Store converted address here
    );

    if (addressResult != 1)
    {
        if (addressResult == 0)
        {
            printf("Invalid destination IP address.\n");
        }
        else
        {
            printf("IP address conversion failed: %d\n",
                   WSAGetLastError());
        }

        goto cleanup;
    }

    printf("Destination configured: %s:%d\n",
           SERVER_IP, SERVER_PORT);


    // -----------------------------------------
    // Step 4: Generate and send telemetry
    // -----------------------------------------

    for (uint32_t sequence = 1;
         sequence <= TOTAL_PACKETS;
         sequence++)
    {
        // Generate a sample temperature in tenths of a degree
        // Example: 252 represents 25.2 degrees Celsius
        int32_t temperatureTenths =
            252 + (int32_t)(sequence % 5) * 2;

        // Convert the temperature into a decimal for display
        double temperature = temperatureTenths / 10.0;


        // -----------------------------------------
        // Step 5: Encode telemetry packet
        // -----------------------------------------

        if (!EncodeTelemetry(
                sequence,               // Current sequence number
                temperatureTenths,      // Temperature in tenths
                packet                  // Buffer to store encoded packet
            ))
        {
            printf("Packet encoding failed.\n");
            goto cleanup;
        }


        // -----------------------------------------
        // Step 6: Send UDP datagram
        // -----------------------------------------

        int bytesSent = sendto(
            senderSocket,                       // UDP socket used to send data
            packet,                             // Encoded telemetry packet
            PACKET_SIZE,                        // Number of bytes to send
            0,                                  // No special sending flags
            (struct sockaddr *)&destinationAddress, // Destination address
            sizeof(destinationAddress)          // Size of destination structure
        );

        if (bytesSent == SOCKET_ERROR)
        {
            printf("Packet transmission failed: %d\n",
                   WSAGetLastError());

            goto cleanup;
        }

        if (bytesSent != PACKET_SIZE)
        {
            printf("Unexpected number of bytes sent: %d\n", bytesSent);
            goto cleanup;
        }

        printf(
            "[TX] Sequence: %u | Temperature: %.1f C | Bytes: %d\n",
            (unsigned int)sequence,
            temperature,
            bytesSent
        );


        // Wait before sending the next telemetry reading
        if (sequence < TOTAL_PACKETS)
        {
            Sleep(
                SEND_INTERVAL_MS   // Delay between packets in milliseconds
            );
        }
    }

    printf("\nAll telemetry packets sent.\n");

    result = 0;


    // -----------------------------------------
    // Step 7: Resource cleanup
    // -----------------------------------------

cleanup:

    // Close the UDP socket if it was successfully created
    if (senderSocket != INVALID_SOCKET)
    {
        if (closesocket(senderSocket) == SOCKET_ERROR)
        {
            printf("Socket closing failed: %d\n", WSAGetLastError());
            result = 1;
        }
        else
        {
            printf("UDP socket closed successfully.\n");
        }

        senderSocket = INVALID_SOCKET;
    }

    // Release Winsock resources
    if (WSACleanup() == SOCKET_ERROR)
    {
        printf("Winsock cleanup failed: %d\n", WSAGetLastError());
        result = 1;
    }
    else
    {
        printf("Winsock cleanup completed.\n");
    }

    return result;
}
