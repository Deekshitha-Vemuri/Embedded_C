/*
    Task 52 - WebSocket Sensor Client

    Build from the task52 folder in an MSVC Developer Command Prompt:
    cl /nologo /W4 /std:c17 /TC client.c /Fe:task52_client.exe /link winhttp.lib

    Run after starting task52_server.exe:
    task52_client.exe
*/

#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0602
#define WINVER 0x0602
#include <windows.h>
#include <winhttp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "config.h"

#pragma comment(lib, "winhttp.lib")

#define RESULT_OK       1
#define RESULT_ERROR    0
#define RESULT_CLOSED  -1

/* Create the WinHTTP session used by the client. */
static HINTERNET initialize_winhttp(void)
{
    HINTERNET session = WinHttpOpen(
        CLIENT_USER_AGENT,                /* Application name. */
        WINHTTP_ACCESS_TYPE_NO_PROXY,     /* Do not use a proxy for localhost. */
        WINHTTP_NO_PROXY_NAME,            /* No proxy server name. */
        WINHTTP_NO_PROXY_BYPASS,          /* No proxy bypass list. */
        0                                 /* Synchronous WinHTTP mode. */
    );

    if (session == NULL)
    {
        printf("[ERROR] WinHttpOpen: %lu\n", GetLastError());
        return NULL;
    }

    /* These timeouts cover HTTP setup, not a blocking WebSocket receive. */
    if (!WinHttpSetTimeouts(
        session,                 /* WinHTTP session handle. */
        DNS_TIMEOUT_MS,          /* DNS lookup timeout. */
        CONNECT_TIMEOUT_MS,      /* TCP connection timeout. */
        HTTP_SEND_TIMEOUT_MS,    /* HTTP request send timeout. */
        HTTP_RECEIVE_TIMEOUT_MS  /* HTTP response timeout. */
    ))
    {
        DWORD error = GetLastError();
        printf("[ERROR] WinHttpSetTimeouts: %lu\n", error);
        WinHttpCloseHandle(session);
        return NULL;
    }

    printf("[INIT] WinHTTP session ready.\n");
    return session;
}

/* Perform the HTTP Upgrade handshake and return the WebSocket handle. */
static HINTERNET connect_websocket(HINTERNET session)
{
    HINTERNET connection = NULL;
    HINTERNET request = NULL;
    HINTERNET websocket = NULL;
    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);

    connection = WinHttpConnect(
        session,            /* Existing WinHTTP session. */
        SERVER_HOST_W,      /* Server IP address. */
        SERVER_PORT,        /* Server TCP port. */
        0                   /* Reserved value; must be zero. */
    );

    if (connection == NULL)
    {
        printf("[ERROR] WinHttpConnect: %lu\n", GetLastError());
        goto cleanup;
    }

    request = WinHttpOpenRequest(
        connection,                    /* Server connection handle. */
        L"GET",                         /* WebSocket handshake uses GET. */
        SERVER_PATH,                    /* WebSocket endpoint path. */
        NULL,                           /* Use default HTTP version. */
        WINHTTP_NO_REFERER,             /* No referring page. */
        WINHTTP_DEFAULT_ACCEPT_TYPES,   /* Default accepted content types. */
        0                               /* ws://, so no HTTPS flag. */
    );

    if (request == NULL)
    {
        printf("[ERROR] WinHttpOpenRequest: %lu\n", GetLastError());
        goto cleanup;
    }

    if (!WinHttpSetOption(
        request,                              /* HTTP request handle. */
        WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, /* Enable WebSocket upgrade. */
        NULL,                                 /* This option needs no data. */
        0                                     /* Data length is zero. */
    ))
    {
        printf("[ERROR] WinHttpSetOption: %lu\n", GetLastError());
        goto cleanup;
    }

    if (!WinHttpSendRequest(
        request,                       /* HTTP request handle. */
        WINHTTP_NO_ADDITIONAL_HEADERS, /* WinHTTP creates required headers. */
        0,                              /* Additional header length. */
        WINHTTP_NO_REQUEST_DATA,        /* Handshake has no HTTP body. */
        0,                              /* Optional body length. */
        0,                              /* Total optional data length. */
        0                               /* Application context value. */
    ))
    {
        printf("[ERROR] WinHttpSendRequest: %lu\n", GetLastError());
        goto cleanup;
    }

    if (!WinHttpReceiveResponse(
        request,    /* HTTP request handle. */
        NULL        /* Reserved parameter. */
    ))
    {
        printf("[ERROR] WinHttpReceiveResponse: %lu\n", GetLastError());
        goto cleanup;
    }

    if (!WinHttpQueryHeaders(
        request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, /* Numeric status. */
        WINHTTP_HEADER_NAME_BY_INDEX, /* Read the status header. */
        &status_code,                 /* Receives status code. */
        &status_size,                 /* Size of status output. */
        WINHTTP_NO_HEADER_INDEX       /* No header index is needed. */
    ))
    {
        printf("[ERROR] WinHttpQueryHeaders: %lu\n", GetLastError());
        goto cleanup;
    }

    printf("[CONNECT] HTTP status: %lu\n", status_code);

    if (status_code != 101)
    {
        printf("[ERROR] Server did not return 101 Switching Protocols.\n");
        goto cleanup;
    }

    websocket = WinHttpWebSocketCompleteUpgrade(
        request,    /* Request handle containing the accepted upgrade. */
        0           /* Application context value. */
    );

    if (websocket == NULL)
    {
        printf("[ERROR] WinHttpWebSocketCompleteUpgrade: %lu\n", GetLastError());
        goto cleanup;
    }

    printf("[CONNECT] WebSocket connection established.\n");

cleanup:
    if (request != NULL) WinHttpCloseHandle(request);
    if (connection != NULL) WinHttpCloseHandle(connection);
    return websocket;
}

/* Generate one JSON message with simulated temperature and humidity. */
static int generate_sensor_json(char *output, size_t output_size)
{
    double temperature = MIN_TEMPERATURE +
        ((double)rand() / (double)RAND_MAX) *
        (MAX_TEMPERATURE - MIN_TEMPERATURE);

    int humidity = MIN_HUMIDITY +
        rand() % (MAX_HUMIDITY - MIN_HUMIDITY + 1);

    int written = snprintf(
        output,                         /* Destination JSON buffer. */
        output_size,                    /* Total destination capacity. */
        "{\"temperature\":%.2f,\"humidity\":%d}",
        temperature,                    /* Simulated temperature. */
        humidity                        /* Simulated humidity. */
    );

    if (written < 0 || (size_t)written >= output_size)
    {
        printf("[ERROR] Sensor JSON buffer is too small.\n");
        return -1;
    }

    return written;
}

/* Send one complete UTF-8 JSON message. */
static int send_sensor_json(HINTERNET websocket, const char *json, DWORD length)
{
    DWORD result = WinHttpWebSocketSend(
        websocket,                                  /* WebSocket handle. */
        WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,/* Complete UTF-8 text message. */
        (PVOID)json,                                /* JSON bytes. */
        length                                      /* Number of JSON bytes. */
    );

    if (result != NO_ERROR)
    {
        printf("[ERROR] WebSocket send: %lu\n", result);
        return RESULT_ERROR;
    }

    printf("[TX] %s\n", json);
    return RESULT_OK;
}

/* Receive one complete text message, joining any fragments. */
static int receive_server_message(
    HINTERNET websocket,
    char *message,
    size_t message_capacity)
{
    char chunk[RECEIVE_CHUNK_SIZE];
    size_t total = 0;

    for (;;)
    {
        DWORD bytes_read = 0;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE buffer_type;

        DWORD result = WinHttpWebSocketReceive(
            websocket,          /* WebSocket handle. */
            chunk,              /* Temporary receive buffer. */
            sizeof(chunk),      /* Temporary buffer capacity. */
            &bytes_read,        /* Receives number of bytes read. */
            &buffer_type        /* Receives the returned data type. */
        );

        if (result != NO_ERROR)
        {
            printf("[ERROR] WebSocket receive: %lu\n", result);
            return RESULT_ERROR;
        }

        if (buffer_type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE)
        {
            USHORT close_code = 0;
            char reason[124] = { 0 };
            DWORD reason_length = 0;

            DWORD close_result = WinHttpWebSocketQueryCloseStatus(
                websocket,       /* WebSocket handle. */
                &close_code,     /* Receives close status code. */
                reason,          /* Receives UTF-8 close reason. */
                123,             /* Maximum reason bytes. */
                &reason_length  /* Receives actual reason length. */
            );

            if (close_result == NO_ERROR && reason_length <= 123)
            {
                reason[reason_length] = '\0';
                printf("[SERVER] Close code %u: %s\n", close_code, reason);
            }
            else
            {
                printf("[SERVER] Close frame received.\n");
            }

            return RESULT_CLOSED;
        }

        if (buffer_type != WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE &&
            buffer_type != WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE)
        {
            printf("[ERROR] Server sent a non-text message.\n");
            return RESULT_ERROR;
        }

        if ((size_t)bytes_read > message_capacity - 1 - total)
        {
            printf("[ERROR] Server response exceeds the message limit.\n");
            return RESULT_ERROR;
        }

        memcpy(message + total, chunk, bytes_read);
        total += bytes_read;

        if (buffer_type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE)
        {
            message[total] = '\0';
            printf("[RX] %s\n", message);
            return RESULT_OK;
        }
    }
}

/* Send a normal WebSocket close frame and release the handle. */
static void close_websocket(HINTERNET websocket)
{
    if (websocket == NULL) return;

    DWORD result = WinHttpWebSocketClose(
        websocket,                               /* WebSocket handle. */
        WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, /* Normal close status. */
        NULL,                                    /* No close reason. */
        0                                        /* Close reason length. */
    );

    if (result != NO_ERROR)
        printf("[WARNING] WebSocket close: %lu\n", result);

    WinHttpCloseHandle(websocket);
}

/* Retry connection attempts with exponential backoff. */
static HINTERNET retry_connection(HINTERNET session)
{
    DWORD delay_seconds = INITIAL_RETRY_DELAY_SEC;

    for (int attempt = 1; attempt <= MAX_RETRY_ATTEMPTS; ++attempt)
    {
        printf("[RETRY] Attempt %d of %d.\n", attempt, MAX_RETRY_ATTEMPTS);

        HINTERNET websocket = connect_websocket(session);
        if (websocket != NULL) return websocket;

        if (attempt < MAX_RETRY_ATTEMPTS)
        {
            printf("[RETRY] Waiting %lu seconds.\n", delay_seconds);
            Sleep(delay_seconds * 1000);

            if (delay_seconds < MAX_RETRY_DELAY_SEC)
            {
                delay_seconds *= 2;
                if (delay_seconds > MAX_RETRY_DELAY_SEC)
                    delay_seconds = MAX_RETRY_DELAY_SEC;
            }
        }
    }

    return NULL;
}

int main(void)
{
    char json[256];
    char response[MAX_MESSAGE_SIZE + 1];
    int completed = 0;

    srand((unsigned int)time(NULL));

    printf("===== TASK 52: WEBSOCKET SENSOR CLIENT =====\n");

    HINTERNET session = initialize_winhttp();
    if (session == NULL) return EXIT_FAILURE;

    HINTERNET websocket = retry_connection(session);
    if (websocket == NULL)
    {
        printf("[ERROR] All connection attempts failed.\n");
        WinHttpCloseHandle(session);
        return EXIT_FAILURE;
    }

    while (completed < TOTAL_MESSAGES)
    {
        int json_length = generate_sensor_json(json, sizeof(json));
        if (json_length < 0) break;

        if (send_sensor_json(websocket, json, (DWORD)json_length) != RESULT_OK)
        {
            printf("[INFO] Send failed. Reconnecting.\n");
            WinHttpCloseHandle(websocket);
            websocket = NULL;
        }
        else
        {
            int receive_result =
                receive_server_message(websocket, response, sizeof(response));

            if (receive_result == RESULT_OK)
            {
                ++completed;
                printf("[INFO] Completed messages: %d/%d\n",
                       completed, TOTAL_MESSAGES);
            }
            else
            {
                if (receive_result == RESULT_CLOSED)
                {
                    printf("[INFO] Server closed the connection.\n");
                    close_websocket(websocket);
                }
                else
                {
                    WinHttpCloseHandle(websocket);
                }

                websocket = NULL;
            }
        }

        if (websocket == NULL && completed < TOTAL_MESSAGES)
        {
            websocket = retry_connection(session);
            if (websocket == NULL)
            {
                printf("[ERROR] Reconnection attempts failed.\n");
                break;
            }
        }

        if (websocket != NULL && completed < TOTAL_MESSAGES)
            Sleep(SENSOR_INTERVAL_MS);
    }

    if (websocket != NULL)
    {
        printf("[CLEANUP] Closing WebSocket.\n");
        close_websocket(websocket);
    }

    WinHttpCloseHandle(session);

    printf("[INFO] Completed %d of %d messages.\n",
           completed, TOTAL_MESSAGES);
    printf("[INFO] Client stopped.\n");

    return (completed == TOTAL_MESSAGES) ? EXIT_SUCCESS : EXIT_FAILURE;
}
