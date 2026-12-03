/*
    Task 46: Windows Named Pipe Client

    Build command (run from the Developer Command Prompt for VS):

    cl /W4 /TC client.c
*/

#define _CRT_SECURE_NO_WARNINGS

#include <windows.h>
#include <stdio.h>
#include <string.h>

// Must match the pipe name used by the server.
#define PIPE_NAME L"\\\\.\\pipe\\EmbeddedCommandPipe"

#define COMMAND_BUFFER_SIZE 128
#define RESPONSE_BUFFER_SIZE 128


int main(void)
{
    printf("====================================\n");
    printf("      WINDOWS NAMED PIPE CLIENT\n");
    printf("====================================\n");

    // Wait until the server's named pipe becomes available.
    BOOL available = WaitNamedPipeW(
        PIPE_NAME,              // Name of the server's named pipe.
        5000                    // Wait for a maximum of 5000 milliseconds.
    );

    if (!available)
    {
        DWORD errorCode = GetLastError();

        printf("[CLIENT] Named pipe is not available. Error: %lu\n",
               (unsigned long)errorCode);

        return 1;
    }

    printf("[CLIENT] Named pipe is available.\n");

    // Open a connection to the server.
    HANDLE hPipe = CreateFileW(
        PIPE_NAME,                          // Name of the existing named pipe.
        GENERIC_READ | GENERIC_WRITE,       // Client needs read and write access.
        0,                                  // Do not share this pipe handle.
        NULL,                               // Use default security settings.
        OPEN_EXISTING,                      // Open an existing named pipe.
        0,                                  // Use normal synchronous operation.
        NULL                                // No template file is used.
    );

    if (hPipe == INVALID_HANDLE_VALUE)
    {
        DWORD errorCode = GetLastError();

        printf("[CLIENT] CreateFileW failed. Error: %lu\n",
               (unsigned long)errorCode);

        return 1;
    }

    printf("[CLIENT] Connected to the server.\n");

    // Set the client handle to message read mode.
    // Named pipe clients otherwise start in byte read mode.
    DWORD pipeMode = PIPE_READMODE_MESSAGE;

    BOOL modeSuccess = SetNamedPipeHandleState(
        hPipe,                  // Handle of the connected named pipe.
        &pipeMode,              // Set the pipe read mode to message mode.
        NULL,                   // Do not change the maximum collection count.
        NULL                    // Do not change the collection timeout.
    );

    if (!modeSuccess)
    {
        DWORD errorCode = GetLastError();

        printf("[CLIENT] SetNamedPipeHandleState failed. Error: %lu\n",
               (unsigned long)errorCode);

        CloseHandle(hPipe);

        return 1;
    }

    // Buffer for the command entered by the user.
    char command[COMMAND_BUFFER_SIZE];

    // Buffer for the response received from the server.
    char response[RESPONSE_BUFFER_SIZE];

    printf("\nEnter command (PING or STATUS): ");

    // Read the command from the keyboard.
    if (fgets(command, sizeof(command), stdin) == NULL)
    {
        printf("[CLIENT] Unable to read command.\n");

        CloseHandle(hPipe);

        return 1;
    }

    // Remove the newline character added by fgets().
    command[strcspn(command, "\r\n")] = '\0';

    // Calculate the command length.
    DWORD commandLength = (DWORD)strlen(command);

    DWORD bytesWritten = 0;

    // Send the command to the server.
    BOOL writeSuccess = WriteFile(
        hPipe,                  // Handle of the connected named pipe.
        command,                // Command data to send.
        commandLength,          // Number of command bytes to send.
        &bytesWritten,          // Stores the number of bytes actually written.
        NULL                    // NULL means synchronous writing.
    );

    if (!writeSuccess)
    {
        DWORD errorCode = GetLastError();

        printf("[CLIENT] WriteFile failed. Error: %lu\n",
               (unsigned long)errorCode);

        CloseHandle(hPipe);

        return 1;
    }

    if (bytesWritten != commandLength)
    {
        printf("[CLIENT] Complete command was not sent.\n");

        CloseHandle(hPipe);

        return 1;
    }

    printf("[CLIENT] Command sent: %s\n", command);

    // Receive the server's response.
    DWORD bytesRead = 0;

    BOOL readSuccess = ReadFile(
        hPipe,                      // Handle of the connected named pipe.
        response,                   // Buffer where server response is stored.
        sizeof(response) - 1,       // Leave one byte for the null terminator.
        &bytesRead,                 // Stores the number of bytes received.
        NULL                        // NULL means synchronous reading.
    );

    if (!readSuccess)
    {
        DWORD errorCode = GetLastError();

        printf("[CLIENT] ReadFile failed. Error: %lu\n",
               (unsigned long)errorCode);

        CloseHandle(hPipe);

        return 1;
    }

    // Add the null terminator to display the response as a C string.
    response[bytesRead] = '\0';

    printf("[CLIENT] Server response: %s\n", response);

    // Close the connection.
    CloseHandle(hPipe);

    printf("[CLIENT] Disconnected from server.\n");

    return 0;
}