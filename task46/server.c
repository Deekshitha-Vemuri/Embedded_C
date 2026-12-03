/*
    Task 46: Windows Named Pipe Command Server

    Build command (run from the Developer Command Prompt for VS):

    cl /W4 /TC server.c

    Commands supported:
        PING   -> PONG
        STATUS -> SERVER RUNNING

    Maximum command length: 63 characters.
*/

#define _CRT_SECURE_NO_WARNINGS

#include <windows.h>
#include <stdio.h>
#include <string.h>

// Name of the named pipe.
#define PIPE_NAME L"\\\\.\\pipe\\EmbeddedCommandPipe"

// Buffer size is 64 bytes.
// One byte is reserved for the null terminator.
#define COMMAND_BUFFER_SIZE 64

// Windows pipe buffer size.
#define PIPE_BUFFER_SIZE 512

// Temporary buffer used to discard oversized messages.
#define DRAIN_BUFFER_SIZE 128


// Different results returned by ReadCommand().
typedef enum
{
    READ_OK,
    READ_EMPTY,
    READ_TOO_LARGE,
    READ_DISCONNECTED,
    READ_FAILED

} READ_RESULT;


// Reads one command sent by the client.
READ_RESULT ReadCommand(
    HANDLE hPipe,
    char* commandBuffer,
    DWORD bufferCapacity
)
{
    DWORD bytesRead = 0;

    // Read one message from the client.
    BOOL success = ReadFile(
        hPipe,                  // Handle of the connected named pipe.
        commandBuffer,          // Buffer where received command is stored.
        bufferCapacity,         // Maximum number of bytes to read.
        &bytesRead,             // Stores the number of bytes actually read.
        NULL                    // NULL means use synchronous reading.
    );

    // Check whether ReadFile() failed.
    if (!success)
    {
        // Get the error immediately after ReadFile() fails.
        DWORD errorCode = GetLastError();

        // The client sent more data than our buffer can hold.
        if (errorCode == ERROR_MORE_DATA)
        {
            printf("[SERVER] Command is too large. Discarding remaining data...\n");

            char drainBuffer[DRAIN_BUFFER_SIZE];

            // Read and discard the remaining parts of this message.
            // This prevents leftover data from affecting the next command.
            while (TRUE)
            {
                DWORD discardedBytes = 0;

                BOOL drainSuccess = ReadFile(
                    hPipe,                  // Connected pipe handle.
                    drainBuffer,            // Temporary buffer for unwanted data.
                    sizeof(drainBuffer),    // Maximum bytes to discard in this read.
                    &discardedBytes,        // Number of discarded bytes.
                    NULL                    // Synchronous reading.
                );

                // The complete message has now been discarded.
                if (drainSuccess)
                {
                    break;
                }

                DWORD drainError = GetLastError();

                // More parts of the same message are still available.
                if (drainError == ERROR_MORE_DATA)
                {
                    continue;
                }

                // Client disconnected while sending the large message.
                if (drainError == ERROR_BROKEN_PIPE ||
                    drainError == ERROR_NO_DATA)
                {
                    return READ_DISCONNECTED;
                }

                printf("[SERVER] Error while discarding message: %lu\n",
                       (unsigned long)drainError);

                return READ_FAILED;
            }

            return READ_TOO_LARGE;
        }

        // Client disconnected.
        if (errorCode == ERROR_BROKEN_PIPE ||
            errorCode == ERROR_NO_DATA)
        {
            return READ_DISCONNECTED;
        }

        printf("[SERVER] ReadFile failed. Error: %lu\n",
               (unsigned long)errorCode);

        return READ_FAILED;
    }

    // Reject an empty message.
    if (bytesRead == 0)
    {
        return READ_EMPTY;
    }

    // We need one extra byte for the null terminator.
    // Therefore, a message filling the entire buffer is rejected.
    if (bytesRead >= bufferCapacity)
    {
        return READ_TOO_LARGE;
    }

    // ReadFile() does not automatically add '\0'.
    // Add it manually to make the received data a C string.
    commandBuffer[bytesRead] = '\0';

    return READ_OK;
}


// Checks the received command and returns the correct response.
const char* ProcessCommand(const char* command)
{
    // strcmp() returns 0 when both strings are equal.
    if (strcmp(command, "PING") == 0)
    {
        return "PONG";
    }

    if (strcmp(command, "STATUS") == 0)
    {
        return "SERVER RUNNING";
    }

    // Command does not match any supported command.
    return "ERROR: UNKNOWN COMMAND";
}


// Sends a response to the connected client.
// Sends a response to the connected client.
BOOL SendResponse(HANDLE hPipe, const char* response)
{
    DWORD bytesWritten = 0;

    // Calculate the response length.
    DWORD responseLength = (DWORD)strlen(response);

    BOOL success = WriteFile(
        hPipe,                  // Handle of the connected named pipe.
        response,               // Response data to send.
        responseLength,         // Number of response bytes to send.
        &bytesWritten,          // Stores the number of bytes actually written.
        NULL                    // NULL means synchronous writing.
    );

    if (!success)
    {
        DWORD errorCode = GetLastError();

        printf("[SERVER] WriteFile failed. Error: %lu\n",
               (unsigned long)errorCode);

        return FALSE;
    }

    if (bytesWritten != responseLength)
    {
        printf("[SERVER] Incomplete response was written.\n");
        return FALSE;
    }

    printf("[SERVER] Response sent: %s\n", response);

    // Wait until the client reads the response from the pipe.
    // This must happen before DisconnectNamedPipe().
    if (!FlushFileBuffers(hPipe))
    {
        DWORD errorCode = GetLastError();

        printf("[SERVER] FlushFileBuffers failed. Error: %lu\n",
               (unsigned long)errorCode);

        return FALSE;
    }

    printf("[SERVER] Client has received the response.\n");

    return TRUE;
}


// Handles one connected client.
void HandleClient(HANDLE hPipe)
{
    char command[COMMAND_BUFFER_SIZE];

    printf("[SERVER] Client connected.\n");

    // Read a command from the client.
    READ_RESULT result = ReadCommand(
        hPipe,                  // Connected pipe handle.
        command,                // Buffer to store the received command.
        sizeof(command)         // Total buffer capacity, including '\0'.
    );

    // Process the result of ReadCommand().
    switch (result)
    {
        case READ_OK:
        {
            printf("[SERVER] Received command: %s\n", command);

            // Find the response for this command.
            const char* response = ProcessCommand(command);

            // Send the response back to the client.
            SendResponse(hPipe, response);

            break;
        }

        case READ_EMPTY:
        {
            printf("[SERVER] Empty command received.\n");

            SendResponse(hPipe, "ERROR: EMPTY COMMAND");

            break;
        }

        case READ_TOO_LARGE:
        {
            printf("[SERVER] Command exceeds the allowed size.\n");

            SendResponse(hPipe, "ERROR: COMMAND TOO LONG");

            break;
        }

        case READ_DISCONNECTED:
        {
            printf("[SERVER] Client disconnected.\n");

            break;
        }

        case READ_FAILED:
        {
            printf("[SERVER] Unable to read command.\n");

            break;
        }
    }
}


// Program execution starts here.
int main(void)
{
    printf("====================================\n");
    printf("   WINDOWS NAMED PIPE SERVER\n");
    printf("====================================\n");

    // Create the named pipe.
    HANDLE hPipe = CreateNamedPipeW(
        PIPE_NAME,                  // Name of the named pipe.
        PIPE_ACCESS_DUPLEX,         // Server can both read and write.
        PIPE_TYPE_MESSAGE |         // Each WriteFile() creates a message.
        PIPE_READMODE_MESSAGE |     // Read data in message mode.
        PIPE_WAIT |                 // Use blocking operations.
        PIPE_REJECT_REMOTE_CLIENTS, // Reject clients connecting remotely.
        1,                          // Maximum number of pipe instances.
        PIPE_BUFFER_SIZE,           // Output buffer size in bytes.
        PIPE_BUFFER_SIZE,           // Input buffer size in bytes.
        0,                          // Default timeout value.
        NULL                        // Use the default security descriptor.
    );

    // Check whether the pipe was created successfully.
    if (hPipe == INVALID_HANDLE_VALUE)
    {
        DWORD errorCode = GetLastError();

        printf("[SERVER] CreateNamedPipeW failed. Error: %lu\n",
               (unsigned long)errorCode);

        return 1;
    }

    printf("[SERVER] Named pipe created successfully.\n");
    printf("[SERVER] Pipe name: \\\\.\\pipe\\EmbeddedCommandPipe\n");

    // Keep accepting clients until a fatal server error occurs.
    while (TRUE)
    {
        printf("\n[SERVER] Waiting for a client...\n");

        // Wait until a client connects.
        BOOL connected = ConnectNamedPipe(
            hPipe,                  // Handle of the named pipe.
            NULL                    // NULL means synchronous connection.
        );

        // Check the connection result.
        if (!connected)
        {
            DWORD errorCode = GetLastError();

            // Client connected just before ConnectNamedPipe() was called.
            // This still means the connection was successful.
            if (errorCode == ERROR_PIPE_CONNECTED)
            {
                connected = TRUE;
            }
            else
            {
                printf("[SERVER] ConnectNamedPipe failed. Error: %lu\n",
                       (unsigned long)errorCode);

                // Try waiting for another client.
                if (errorCode == ERROR_NO_DATA)
                {
                    DisconnectNamedPipe(hPipe);
                    continue;
                }

                // Stop the server if an unexpected connection error occurs.
                break;
            }
        }

        if (connected)
        {
            // Receive and process one command from this client.
            HandleClient(hPipe);
        }

        // Disconnect the client but keep the pipe handle.
        // The same pipe instance can accept another client.
        if (!DisconnectNamedPipe(hPipe))
        {
            DWORD errorCode = GetLastError();

            printf("[SERVER] DisconnectNamedPipe failed. Error: %lu\n",
                   (unsigned long)errorCode);
        }

        printf("[SERVER] Client session finished.\n");
    }

    // Release the pipe handle when the server stops.
    CloseHandle(hPipe);

    printf("[SERVER] Server stopped.\n");

    return 0;
}