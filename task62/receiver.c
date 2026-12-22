
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <process.h>
#include <conio.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RECEIVER_DEFAULT_PORT 5000
#define RECEIVER_LINE_SIZE 512
#define RECEIVER_COMMAND_SIZE 128

typedef struct
{
    SOCKET client_socket;

    CRITICAL_SECTION console_lock;
    int console_lock_initialized;

    char input_line[RECEIVER_COMMAND_SIZE];
    size_t input_length;

    volatile LONG disconnected;

} ReceiverContext;


/* Converts the optional command-line port into a valid TCP port. */
static int receiver_parse_port(
    const char *text,
    unsigned short *port)
{
    unsigned long value;
    char *endptr;

    if (text == NULL || port == NULL ||
        *text == '\0' || *text == '-')
    {
        return 0;
    }

    errno = 0;

    value = strtoul(text, &endptr, 10);

    if (errno == ERANGE ||
        endptr == text ||
        *endptr != '\0' ||
        value == 0 ||
        value > 65535)
    {
        return 0;
    }

    *port = (unsigned short)value;

    return 1;
}


/* Sends a complete command, handling partial send operations. */
static int receiver_send_all(
    SOCKET client_socket,
    const char *data,
    size_t length)
{
    size_t total_sent = 0;

    while (total_sent < length)
    {
        int sent = send(
            client_socket,
            data + total_sent,
            (int)(length - total_sent),
            0);

        if (sent == SOCKET_ERROR)
        {
            fprintf(stderr,
                    "Command transmission failed: %d\n",
                    WSAGetLastError());

            return 0;
        }

        if (sent == 0)
        {
            return 0;
        }

        total_sent += (size_t)sent;
    }

    return 1;
}


/*
 * Displays an incoming message without losing
 * the command currently being typed.
 */
static void receiver_display_message(
    ReceiverContext *context,
    const char *message)
{
    const char *label;

    if (strncmp(message, "STATUS ", 7) == 0 ||
        strncmp(message, "ERROR ", 6) == 0)
    {
        label = "RESPONSE";
    }
    else
    {
        label = "TELEMETRY";
    }

    EnterCriticalSection(&context->console_lock);

    /*
     * Move to a new line, display the message,
     * redraw the command prompt and restore typed text.
     */
    printf("\r\n[%s] %s\r\n> ", label, message);

    if (context->input_length > 0)
    {
        fwrite(
            context->input_line,
            1,
            context->input_length,
            stdout);
    }

    fflush(stdout);

    LeaveCriticalSection(&context->console_lock);
}


/* Displays a local message while preserving current input. */
static void receiver_display_notice(
    ReceiverContext *context,
    const char *message)
{
    EnterCriticalSection(&context->console_lock);

    printf("\r\n%s\r\n> ", message);

    if (context->input_length > 0)
    {
        fwrite(
            context->input_line,
            1,
            context->input_length,
            stdout);
    }

    fflush(stdout);

    LeaveCriticalSection(&context->console_lock);
}


/* Receives telemetry and extracts newline-delimited messages. */
static unsigned __stdcall receiver_receive_worker(void *argument)
{
    ReceiverContext *context = argument;

    char buffer[256];
    char line[RECEIVER_LINE_SIZE];

    size_t line_length = 0;
    int discarding_line = 0;

    for (;;)
    {
        int received = recv(
            context->client_socket,
            buffer,
            sizeof(buffer),
            0);

        if (received == 0)
        {
            receiver_display_notice(
                context,
                "[RECEIVER] Hub disconnected.");

            break;
        }

        if (received == SOCKET_ERROR)
        {
            int error = WSAGetLastError();

            if (error != WSAESHUTDOWN)
            {
                char error_message[100];

                snprintf(
                    error_message,
                    sizeof(error_message),
                    "[RECEIVER] Receive error: %d",
                    error);

                receiver_display_notice(
                    context,
                    error_message);
            }

            break;
        }

        /* Process every received byte. */
        for (int i = 0; i < received; i++)
        {
            char ch = buffer[i];

            if (ch == '\n')
            {
                if (discarding_line)
                {
                    receiver_display_notice(
                        context,
                        "[RECEIVER] Discarded oversized message.");
                }
                else
                {
                    /* Remove an optional carriage return. */
                    if (line_length > 0 &&
                        line[line_length - 1] == '\r')
                    {
                        line_length--;
                    }

                    line[line_length] = '\0';

                    /* Display every complete incoming message. */
                    if (line_length > 0)
                    {
                        receiver_display_message(
                            context,
                            line);
                    }
                }

                line_length = 0;
                discarding_line = 0;
            }
            else if (!discarding_line)
            {
                if (line_length < sizeof(line) - 1)
                {
                    line[line_length++] = ch;
                }
                else
                {
                    /* Discard an oversized line until its newline. */
                    discarding_line = 1;
                    line_length = 0;
                }
            }
        }
    }

    InterlockedExchange(&context->disconnected, 1);

    return 0;
}


/*
 * Handles one keyboard character.
 * Returns 1 when the user requests application exit.
 */
static int receiver_handle_key(
    ReceiverContext *context,
    int key,
    SOCKET client_socket)
{
    char command[RECEIVER_COMMAND_SIZE];
    size_t command_length = 0;

    /* Ignore special keys that return two codes. */
    if (key == 0 || key == 0xE0)
    {
        return 0;
    }

    /* Handle Enter. */
    if (key == '\r' || key == '\n')
    {
        EnterCriticalSection(&context->console_lock);

        printf("\r\n");

        command_length = context->input_length;

        memcpy(
            command,
            context->input_line,
            command_length);

        command[command_length] = '\0';

        context->input_length = 0;
        context->input_line[0] = '\0';

        LeaveCriticalSection(&context->console_lock);

        /* STATUS command. */
        if (strcmp(command, "STATUS") == 0)
        {
            if (!receiver_send_all(
                    client_socket,
                    "STATUS\n",
                    sizeof("STATUS\n") - 1))
            {
                receiver_display_notice(
                    context,
                    "Unable to send STATUS command.");

                return 1;
            }

            receiver_display_notice(
                context,
                "STATUS command sent.");
        }
        /* EXIT command. */
        else if (strcmp(command, "EXIT") == 0)
        {
            return 1;
        }
        else if (command_length > 0)
        {
            receiver_display_notice(
                context,
                "Unknown command. Enter STATUS or EXIT.");
        }
        else
        {
            EnterCriticalSection(&context->console_lock);
            printf("> ");
            fflush(stdout);
            LeaveCriticalSection(&context->console_lock);
        }

        return 0;
    }

    /* Handle Backspace. */
    if (key == '\b')
    {
        EnterCriticalSection(&context->console_lock);

        if (context->input_length > 0)
        {
            context->input_length--;

            context->input_line[context->input_length] = '\0';

            printf("\b \b");
            fflush(stdout);
        }

        LeaveCriticalSection(&context->console_lock);

        return 0;
    }

    /* Accept printable characters only. */
    if (isprint((unsigned char)key))
    {
        EnterCriticalSection(&context->console_lock);

        if (context->input_length <
            sizeof(context->input_line) - 1)
        {
            context->input_line[context->input_length++] =
                (char)key;

            context->input_line[context->input_length] = '\0';

            putchar(key);
            fflush(stdout);
        }
        else
        {
            putchar('\a');
            fflush(stdout);
        }

        LeaveCriticalSection(&context->console_lock);
    }

    return 0;
}


/* Starts the TCP receiver and accepts STATUS commands from the console. */
int main(int argc, char *argv[])
{
    WSADATA wsa_data;

    SOCKET server_socket = INVALID_SOCKET;
    SOCKET client_socket = INVALID_SOCKET;

    struct sockaddr_in server_address;

    ReceiverContext context;

    HANDLE receive_thread = NULL;
    uintptr_t raw_thread;

    unsigned short port = RECEIVER_DEFAULT_PORT;

    int wsa_started = 0;
    int exit_code = EXIT_FAILURE;
    int exit_requested = 0;

    /* Initialize the receiver context. */
    memset(&context, 0, sizeof(context));

    context.client_socket = INVALID_SOCKET;

    /* Validate the optional port argument. */
    if (argc > 2 ||
        (argc == 2 &&
         !receiver_parse_port(argv[1], &port)))
    {
        fprintf(stderr, "Usage: Receiver.exe [port]\n");
        return EXIT_FAILURE;
    }

    /* Initialize Winsock. */
    int result = WSAStartup(MAKEWORD(2, 2), &wsa_data);

    if (result != 0)
    {
        fprintf(stderr, "WSAStartup failed: %d\n", result);
        return EXIT_FAILURE;
    }

    wsa_started = 1;

    /* Create the TCP server socket. */
    server_socket = socket(
        AF_INET,
        SOCK_STREAM,
        IPPROTO_TCP);

    if (server_socket == INVALID_SOCKET)
    {
        fprintf(stderr,
                "Server socket creation failed: %d\n",
                WSAGetLastError());

        goto cleanup;
    }

    /* Configure the local loopback address and port. */
    memset(&server_address, 0, sizeof(server_address));

    server_address.sin_family = AF_INET;
    server_address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    server_address.sin_port = htons(port);

    /* Associate the server socket with the local address. */
    if (bind(
            server_socket,
            (struct sockaddr *)&server_address,
            sizeof(server_address)) == SOCKET_ERROR)
    {
        fprintf(stderr, "bind failed: %d\n", WSAGetLastError());
        goto cleanup;
    }

    /* Start listening for the sensor hub. */
    if (listen(server_socket, 1) == SOCKET_ERROR)
    {
        fprintf(stderr, "listen failed: %d\n", WSAGetLastError());
        goto cleanup;
    }

    printf("Telemetry Receiver listening on 127.0.0.1:%hu\n", port);
    printf("Waiting for Virtual Sensor Hub...\n");

    /* Accept one connection from the sensor hub. */
    client_socket = accept(server_socket, NULL, NULL);

    if (client_socket == INVALID_SOCKET)
    {
        fprintf(stderr, "accept failed: %d\n", WSAGetLastError());
        goto cleanup;
    }

    printf("Virtual Sensor Hub connected.\n");

    /* Only one connection is required by this receiver. */
    closesocket(server_socket);
    server_socket = INVALID_SOCKET;

    context.client_socket = client_socket;

    /* Initialize synchronization for shared console output. */
    InitializeCriticalSection(&context.console_lock);
    context.console_lock_initialized = 1;

    /* Start the worker that receives and displays telemetry. */
    raw_thread = _beginthreadex(
        NULL,
        0,
        receiver_receive_worker,
        &context,
        0,
        NULL);

    if (raw_thread == 0)
    {
        fprintf(stderr, "Unable to start receiver thread.\n");
        goto cleanup;
    }

    receive_thread = (HANDLE)raw_thread;

    printf("\nCommands: STATUS, EXIT\n");
    printf("> ");
    fflush(stdout);

    /*
     * Main thread reads keyboard input without blocking.
     * Receiver thread independently handles incoming TCP data.
     */
    while (!exit_requested)
    {
        if (InterlockedCompareExchange(
                &context.disconnected,
                0,
                0))
        {
            break;
        }

        if (_kbhit())
        {
            int key = _getch();

            exit_requested = receiver_handle_key(
                &context,
                key,
                client_socket);
        }
        else
        {
            Sleep(20);
        }
    }

    exit_code = EXIT_SUCCESS;

cleanup:

    /*
     * Wake the receiving thread before waiting for it.
     * The socket is closed only after the thread has finished.
     */
    if (client_socket != INVALID_SOCKET && receive_thread != NULL)
    {
        shutdown(client_socket, SD_BOTH);
    }

    if (receive_thread != NULL)
    {
        DWORD wait_result = WaitForSingleObject(
            receive_thread,
            INFINITE);

        if (wait_result == WAIT_OBJECT_0)
        {
            CloseHandle(receive_thread);
        }
        else
        {
            fprintf(stderr, "Unable to join receiver thread.\n");
            exit_code = EXIT_FAILURE;
        }
    }

    if (context.console_lock_initialized)
    {
        DeleteCriticalSection(&context.console_lock);
        context.console_lock_initialized = 0;
    }

    if (client_socket != INVALID_SOCKET)
    {
        closesocket(client_socket);
    }

    if (server_socket != INVALID_SOCKET)
    {
        closesocket(server_socket);
    }

    if (wsa_started)
    {
        WSACleanup();
    }

    printf("\nTelemetry Receiver stopped.\n");

    return exit_code;
}
