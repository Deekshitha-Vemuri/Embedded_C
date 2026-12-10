#ifndef TASK52_CONFIG_H
#define TASK52_CONFIG_H

/* Shared settings for the Task 52 client and test server. */
#define SERVER_HOST                 "127.0.0.1"   /* Local server IPv4 address. */
#define SERVER_HOST_W               L"127.0.0.1"  /* Same address as a wide string for WinHTTP. */
#define SERVER_PORT                 8765          /* TCP port used by the server. */
#define SERVER_PATH                 L"/"          /* WebSocket endpoint path. */

#define CLIENT_USER_AGENT           L"Task52-C-WebSocket-Client/1.0" /* Client name. */

#define DNS_TIMEOUT_MS              5000          /* HTTP DNS timeout in milliseconds. */
#define CONNECT_TIMEOUT_MS          5000          /* TCP connect timeout in milliseconds. */
#define HTTP_SEND_TIMEOUT_MS        5000          /* HTTP request send timeout in milliseconds. */
#define HTTP_RECEIVE_TIMEOUT_MS     5000          /* HTTP response timeout in milliseconds. */

#define TOTAL_MESSAGES              10            /* Successful sensor exchanges before exit. */
#define SENSOR_INTERVAL_MS          2000          /* Delay between sensor messages. */

#define MAX_RETRY_ATTEMPTS          5             /* Attempts in one retry cycle. */
#define INITIAL_RETRY_DELAY_SEC     1             /* First retry delay in seconds. */
#define MAX_RETRY_DELAY_SEC         16            /* Maximum retry delay in seconds. */

#define RECEIVE_CHUNK_SIZE          1024          /* Temporary receive buffer size. */
#define MAX_MESSAGE_SIZE            4096          /* Maximum complete WebSocket message size. */

#define MIN_TEMPERATURE             20.0          /* Lowest simulated temperature. */
#define MAX_TEMPERATURE             35.0          /* Highest simulated temperature. */
#define MIN_HUMIDITY                40            /* Lowest simulated humidity. */
#define MAX_HUMIDITY                80            /* Highest simulated humidity. */

#define SERVER_CLOSE_AFTER_MESSAGES 0             /* 0 keeps connection open; otherwise close after N messages. */
#define SERVER_FRAGMENT_RESPONSES   1             /* 1 sends responses in two fragments; 0 sends one frame. */

#endif
