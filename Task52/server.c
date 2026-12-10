/*
    Task 52 - C WebSocket Test Server

    Build from the task52 folder in an MSVC Developer Command Prompt:
    cl /nologo /W4 /std:c17 /TC server.c /Fe:task52_server.exe /link ws2_32.lib bcrypt.lib

    Run in Terminal 1:
    task52_server.exe

    The server uses Winsock for TCP and Windows CNG for SHA-1.
*/

#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0602
#define WINVER 0x0602

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "config.h"

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")

#define HTTP_BUFFER_SIZE 8192
#define WS_GUID "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

/* Receive exactly length bytes from a connected TCP socket. */
static int recv_exact(SOCKET client, unsigned char *buffer, size_t length)
{
    size_t received = 0;

    while (received < length)
    {
        int result = recv(
            client,                            /* Connected client socket. */
            (char *)buffer + received,         /* Destination buffer position. */
            (int)(length - received),          /* Number of bytes still needed. */
            0                                  /* No special receive flags. */
        );

        if (result <= 0) return 0;
        received += (size_t)result;
    }

    return 1;
}

/* Send all bytes to a connected TCP client. */
static int send_all(SOCKET client, const unsigned char *buffer, size_t length)
{
    size_t sent = 0;

    while (sent < length)
    {
        int result = send(
            client,                            /* Connected client socket. */
            (const char *)buffer + sent,       /* Source position. */
            (int)(length - sent),              /* Number of bytes still to send. */
            0                                  /* No special send flags. */
        );

        if (result <= 0) return 0;
        sent += (size_t)result;
    }

    return 1;
}

/* Encode input bytes as Base64 text. */
static void base64_encode(
    const unsigned char *input,
    size_t input_length,
    char *output)
{
    static const char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    size_t in = 0;
    size_t out = 0;

    while (in < input_length)
    {
        size_t remaining = input_length - in;
        unsigned int a = input[in++];
        unsigned int b = (remaining > 1) ? input[in++] : 0;
        unsigned int c = (remaining > 2) ? input[in++] : 0;

        output[out++] = alphabet[(a >> 2) & 0x3F];
        output[out++] = alphabet[((a & 0x03) << 4) | ((b >> 4) & 0x0F)];
        output[out++] = (remaining > 1)
            ? alphabet[((b & 0x0F) << 2) | ((c >> 6) & 0x03)]
            : '=';
        output[out++] = (remaining > 2)
            ? alphabet[c & 0x3F]
            : '=';
    }

    output[out] = '\0';
}

/* Calculate the SHA-1 digest with Windows CNG. */
static int calculate_sha1(
    const unsigned char *input,
    ULONG input_length,
    unsigned char digest[20])
{
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    PUCHAR hash_object = NULL;
    DWORD object_size = 0;
    DWORD returned_size = 0;
    NTSTATUS status;
    int success = 0;

    status = BCryptOpenAlgorithmProvider(
        &algorithm,             /* Receives the algorithm provider handle. */
        BCRYPT_SHA1_ALGORITHM,  /* Select the SHA-1 algorithm. */
        NULL,                   /* Use the default provider. */
        0                       /* No special flags. */
    );

    if (status < 0) goto cleanup;

    status = BCryptGetProperty(
        algorithm,                  /* SHA-1 provider handle. */
        BCRYPT_OBJECT_LENGTH,       /* Ask for the hash object size. */
        (PUCHAR)&object_size,       /* Receives the object size. */
        sizeof(object_size),        /* Size of the output variable. */
        &returned_size,             /* Receives the number of output bytes. */
        0                           /* No special flags. */
    );

    if (status < 0) goto cleanup;

    hash_object = (PUCHAR)HeapAlloc(
        GetProcessHeap(),           /* Use the current process heap. */
        0,                          /* No special heap flags. */
        object_size                 /* Number of bytes to allocate. */
    );

    if (hash_object == NULL) goto cleanup;

    status = BCryptCreateHash(
        algorithm,                  /* Algorithm provider handle. */
        &hash,                      /* Receives the hash handle. */
        hash_object,                /* Memory for the hash object. */
        object_size,                /* Size of that memory. */
        NULL,                       /* No secret key is used for SHA-1 here. */
        0,                          /* Secret key length. */
        0                           /* No special flags. */
    );

    if (status < 0) goto cleanup;

    status = BCryptHashData(
        hash,                       /* Hash handle. */
        (PUCHAR)input,              /* Input bytes to hash. */
        input_length,               /* Number of input bytes. */
        0                           /* No special flags. */
    );

    if (status < 0) goto cleanup;

    status = BCryptFinishHash(
        hash,                       /* Hash handle. */
        digest,                     /* Receives the SHA-1 digest. */
        20,                         /* SHA-1 digest is 20 bytes. */
        0                           /* No special flags. */
    );

    if (status < 0) goto cleanup;

    success = 1;

cleanup:
    if (hash != NULL) BCryptDestroyHash(hash);
    if (hash_object != NULL) HeapFree(GetProcessHeap(), 0, hash_object);
    if (algorithm != NULL) BCryptCloseAlgorithmProvider(algorithm, 0);

    if (!success)
        printf("[SERVER ERROR] Windows CNG SHA-1 operation failed: 0x%08lx\n",
               (unsigned long)status);

    return success;
}

/* Read HTTP headers through the empty line that ends the request. */
static int read_http_headers(SOCKET client, char *buffer, size_t capacity)
{
    size_t used = 0;

    while (used + 1 < capacity)
    {
        char byte;
        int result = recv(
            client,     /* Connected client socket. */
            &byte,      /* Receives one header byte. */
            1,          /* Read one byte at a time. */
            0           /* No special receive flags. */
        );

        if (result <= 0) return 0;

        buffer[used++] = byte;
        buffer[used] = '\0';

        if (used >= 4 && memcmp(buffer + used - 4, "\r\n\r\n", 4) == 0)
            return 1;
    }

    return 0;
}

/* Find Sec-WebSocket-Key in the HTTP headers. */
static int extract_websocket_key(
    const char *headers,
    char *key,
    size_t key_capacity)
{
    const char *line = headers;
    const char *name = "Sec-WebSocket-Key:";

    while (*line != '\0')
    {
        if (_strnicmp(line, name, strlen(name)) == 0)
        {
            const char *value = line + strlen(name);
            size_t length;

            while (*value == ' ' || *value == '\t') ++value;

            length = strcspn(value, "\r\n");
            if (length == 0 || length >= key_capacity) return 0;

            memcpy(key, value, length);
            key[length] = '\0';
            return 1;
        }

        line = strstr(line, "\r\n");
        if (line == NULL) break;
        line += 2;
    }

    return 0;
}

/* Complete the server side of the HTTP WebSocket Upgrade handshake. */
static int perform_handshake(SOCKET client)
{
    char request[HTTP_BUFFER_SIZE] = { 0 };
    char key[128];
    char combined[256];
    unsigned char digest[20];
    char accept_value[32];
    char response[512];

    if (!read_http_headers(client, request, sizeof(request)))
    {
        printf("[SERVER] Could not read complete HTTP headers.\n");
        return 0;
    }

    printf("[SERVER] HTTP request received:\n%s", request);

    if (strncmp(request, "GET ", 4) != 0 ||
        strstr(request, "Upgrade: websocket") == NULL &&
        strstr(request, "upgrade: websocket") == NULL)
    {
        printf("[SERVER] Request is not a supported WebSocket upgrade.\n");
        return 0;
    }

    if (!extract_websocket_key(request, key, sizeof(key)))
    {
        printf("[SERVER] Sec-WebSocket-Key header is missing.\n");
        return 0;
    }

    if (snprintf(combined, sizeof(combined), "%s%s", key, WS_GUID) >=
        (int)sizeof(combined))
    {
        return 0;
    }

    if (!calculate_sha1(
        (const unsigned char *)combined, /* Key followed by the WebSocket GUID. */
        (ULONG)strlen(combined),         /* Number of bytes to hash. */
        digest))                         /* Receives the 20-byte SHA-1 result. */
    {
        return 0;
    }

    base64_encode(digest, sizeof(digest), accept_value);

    snprintf(
        response,
        sizeof(response),
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: %s\r\n"
        "\r\n",
        accept_value
    );

    if (!send_all(client, (const unsigned char *)response, strlen(response)))
    {
        printf("[SERVER] Could not send handshake response.\n");
        return 0;
    }

    printf("[SERVER] WebSocket handshake completed.\n");
    return 1;
}

/* Send one unmasked WebSocket frame from server to client. */
static int send_frame(
    SOCKET client,
    int final_frame,
    unsigned char opcode,
    const unsigned char *payload,
    size_t payload_length)
{
    unsigned char header[10];
    size_t header_length;

    header[0] = (unsigned char)((final_frame ? 0x80 : 0x00) | opcode);

    if (payload_length < 126)
    {
        header[1] = (unsigned char)payload_length;
        header_length = 2;
    }
    else if (payload_length <= 65535)
    {
        header[1] = 126;
        header[2] = (unsigned char)(payload_length >> 8);
        header[3] = (unsigned char)payload_length;
        header_length = 4;
    }
    else
    {
        uint64_t length64 = (uint64_t)payload_length;
        header[1] = 127;

        for (int i = 0; i < 8; ++i)
            header[2 + i] = (unsigned char)(length64 >> (56 - i * 8));

        header_length = 10;
    }

    if (!send_all(client, header, header_length)) return 0;

    if (payload_length > 0 &&
        !send_all(client, payload, payload_length))
        return 0;

    return 1;
}

/* Send a Close control frame with a status code and reason. */
static int send_close_frame(SOCKET client, USHORT code, const char *reason)
{
    unsigned char payload[125];
    size_t reason_length = strlen(reason);

    if (reason_length > 123) reason_length = 123;

    payload[0] = (unsigned char)(code >> 8);
    payload[1] = (unsigned char)code;
    memcpy(payload + 2, reason, reason_length);

    return send_frame(
        client,                 /* Connected client socket. */
        1,                      /* Control frame is final. */
        0x8,                    /* WebSocket Close opcode. */
        payload,                /* Close code and reason. */
        reason_length + 2       /* Payload length in bytes. */
    );
}

/* Send a text response in one frame or two fragments. */
static int send_text_response(SOCKET client, const char *text)
{
    size_t length = strlen(text);

#if SERVER_FRAGMENT_RESPONSES
    if (length > 1)
    {
        size_t first_length = length / 2;

        if (!send_frame(
            client,                      /* Connected client socket. */
            0,                           /* First fragment is not final. */
            0x1,                         /* First frame is a text frame. */
            (const unsigned char *)text, /* First part of response. */
            first_length))               /* First part length. */
            return 0;

        return send_frame(
            client,                                      /* Connected client socket. */
            1,                                           /* Second fragment is final. */
            0x0,                                         /* Continuation frame opcode. */
            (const unsigned char *)text + first_length, /* Remaining response bytes. */
            length - first_length                       /* Remaining byte count. */
        );
    }
#endif

    return send_frame(
        client,                      /* Connected client socket. */
        1,                           /* Complete message is final. */
        0x1,                         /* Text frame opcode. */
        (const unsigned char *)text, /* Response bytes. */
        length                       /* Response length. */
    );
}

/*
    Receive a complete masked client text message.
    Return 1 for a message, 0 for an error/disconnect, and -1 for Close.
*/
static int receive_client_message(
    SOCKET client,
    char *message,
    size_t message_capacity)
{
    size_t total = 0;
    int message_started = 0;

    for (;;)
    {
        unsigned char header[2];
        unsigned char extended[8];
        unsigned char mask[4];
        unsigned char *payload;
        uint64_t payload_length;
        unsigned char opcode;
        int final_frame;
        int masked;

        if (!recv_exact(client, header, 2)) return 0;

        final_frame = (header[0] & 0x80) != 0;
        opcode = header[0] & 0x0F;
        masked = (header[1] & 0x80) != 0;
        payload_length = header[1] & 0x7F;

        if (!masked)
        {
            printf("[SERVER] Client frame was not masked.\n");
            return 0;
        }

        if (payload_length == 126)
        {
            if (!recv_exact(client, extended, 2)) return 0;
            payload_length = ((uint64_t)extended[0] << 8) | extended[1];
        }
        else if (payload_length == 127)
        {
            if (!recv_exact(client, extended, 8)) return 0;
            payload_length = 0;

            for (int i = 0; i < 8; ++i)
                payload_length = (payload_length << 8) | extended[i];
        }

        if (payload_length > MAX_MESSAGE_SIZE)
        {
            printf("[SERVER] Frame exceeds configured size limit.\n");
            return 0;
        }

        if (!recv_exact(client, mask, 4)) return 0;

        payload = (unsigned char *)malloc((size_t)payload_length + 1);
        if (payload == NULL) return 0;

        if (payload_length > 0 &&
            !recv_exact(client, payload, (size_t)payload_length))
        {
            free(payload);
            return 0;
        }

        for (uint64_t i = 0; i < payload_length; ++i)
            payload[i] ^= mask[i % 4];

        payload[payload_length] = '\0';

        if (opcode == 0x8)
        {
            printf("[SERVER] Client sent Close.\n");

            if (payload_length >= 2)
            {
                send_frame(
                    client,                     /* Connected client socket. */
                    1,                          /* Final control frame. */
                    0x8,                        /* Close opcode. */
                    payload,                    /* Echo close code and reason. */
                    (size_t)payload_length      /* Close payload length. */
                );
            }
            else
            {
                send_close_frame(client, 1000, "Normal closure");
            }

            free(payload);
            return -1;
        }

        if (opcode == 0x9)
        {
            int pong_ok = send_frame(
                client,                     /* Connected client socket. */
                1,                          /* Pong frame is final. */
                0xA,                        /* Pong opcode. */
                payload,                    /* Copy Ping payload. */
                (size_t)payload_length      /* Ping payload length. */
            );

            free(payload);
            if (!pong_ok) return 0;
            continue;
        }

        if (opcode == 0x1)
        {
            if (message_started)
            {
                free(payload);
                return 0;
            }
            message_started = 1;
        }
        else if (opcode != 0x0 || !message_started)
        {
            free(payload);
            printf("[SERVER] Unsupported or unexpected frame opcode.\n");
            return 0;
        }

        if ((size_t)payload_length > message_capacity - 1 - total)
        {
            free(payload);
            printf("[SERVER] Message exceeds configured size limit.\n");
            return 0;
        }

        memcpy(message + total, payload, (size_t)payload_length);
        total += (size_t)payload_length;
        free(payload);

        if (final_frame)
        {
            message[total] = '\0';
            return 1;
        }
    }
}

/* Handle messages from one connected client. */
static void handle_client(SOCKET client)
{
    int messages = 0;
    char incoming[MAX_MESSAGE_SIZE + 1];
    char response[MAX_MESSAGE_SIZE + 256];

    if (!perform_handshake(client)) return;

    for (;;)
    {
        int receive_result = receive_client_message(
            client,                 /* Connected client socket. */
            incoming,               /* Destination for the complete message. */
            sizeof(incoming)        /* Destination buffer capacity. */
        );

        if (receive_result == 0)
        {
            printf("[SERVER] Client disconnected or frame error occurred.\n");
            break;
        }

        if (receive_result == -1)
        {
            printf("[SERVER] Close handshake completed.\n");
            break;
        }

        ++messages;
        printf("[SERVER RX] %s\n", incoming);

        int written = snprintf(
            response,                           /* Destination response buffer. */
            sizeof(response),                    /* Destination buffer capacity. */
            "{\"status\":\"received\",\"sensor\":%s}",
            incoming                            /* Sensor JSON received from client. */
        );

        if (written < 0 || (size_t)written >= sizeof(response))
        {
            send_close_frame(client, 1009, "Response too large");
            break;
        }

        if (!send_text_response(client, response))
        {
            printf("[SERVER] Could not send response.\n");
            break;
        }

        printf("[SERVER TX] %s\n", response);

        if (SERVER_CLOSE_AFTER_MESSAGES > 0 &&
            messages >= SERVER_CLOSE_AFTER_MESSAGES)
        {
            printf("[SERVER] Sending configured Close frame.\n");
            send_close_frame(client, 1000, "Configured test close");
            break;
        }
    }
}

int main(void)
{
    WSADATA winsock_data;
    SOCKET listen_socket;
    struct sockaddr_in address;
    int reuse_address = 1;

    printf("===== TASK 52: C WEBSOCKET TEST SERVER =====\n");

    int startup_result = WSAStartup(
        MAKEWORD(2, 2),     /* Request Winsock version 2.2. */
        &winsock_data       /* Receives Winsock startup information. */
    );

    if (startup_result != 0)
    {
        printf("[SERVER ERROR] WSAStartup: %d\n", startup_result);
        return EXIT_FAILURE;
    }

    listen_socket = socket(
        AF_INET,        /* Use IPv4. */
        SOCK_STREAM,    /* Use TCP. */
        IPPROTO_TCP     /* Use TCP protocol. */
    );

    if (listen_socket == INVALID_SOCKET)
    {
        printf("[SERVER ERROR] socket: %d\n", WSAGetLastError());
        WSACleanup();
        return EXIT_FAILURE;
    }

    setsockopt(
        listen_socket,                  /* Listening socket. */
        SOL_SOCKET,                     /* Socket-level option. */
        SO_REUSEADDR,                   /* Allow quick local address reuse. */
        (const char *)&reuse_address,   /* Address of option value. */
        sizeof(reuse_address)           /* Size of option value. */
    );

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(SERVER_PORT);
    inet_pton(AF_INET, SERVER_HOST, &address.sin_addr);

    if (bind(
        listen_socket,                      /* Socket to bind. */
        (struct sockaddr *)&address,        /* Local address and port. */
        sizeof(address)                     /* Address structure size. */
    ) == SOCKET_ERROR)
    {
        printf("[SERVER ERROR] bind: %d\n", WSAGetLastError());
        closesocket(listen_socket);
        WSACleanup();
        return EXIT_FAILURE;
    }

    if (listen(
        listen_socket,  /* Bound listening socket. */
        SOMAXCONN       /* Maximum pending connection queue. */
    ) == SOCKET_ERROR)
    {
        printf("[SERVER ERROR] listen: %d\n", WSAGetLastError());
        closesocket(listen_socket);
        WSACleanup();
        return EXIT_FAILURE;
    }

    printf("[SERVER] Listening on ws://%s:%d/\n", SERVER_HOST, SERVER_PORT);
    printf("[SERVER] Press Ctrl+C to stop.\n");

    for (;;)
    {
        SOCKET client = accept(
            listen_socket,  /* Listening socket. */
            NULL,           /* Client address is not needed. */
            NULL            /* Client address length is not needed. */
        );

        if (client == INVALID_SOCKET)
        {
            printf("[SERVER ERROR] accept: %d\n", WSAGetLastError());
            break;
        }

        printf("\n[SERVER] Client connected.\n");
        handle_client(client);

        shutdown(client, SD_BOTH);
        closesocket(client);

        printf("[SERVER] Client socket closed.\n");
    }

    closesocket(listen_socket);
    WSACleanup();
    return EXIT_SUCCESS;
}
