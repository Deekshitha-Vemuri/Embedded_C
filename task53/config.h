#ifndef TASK53_CONFIG_H
#define TASK53_CONFIG_H

/* Maximum number of characters allowed in the hostname, including the final null character. */
#define HOST_BUFFER_CHARS 256

/* Maximum number of characters allowed in the complete user input. */
#define INPUT_BUFFER_CHARS 272

/* Maximum number of characters used to display a certificate name. */
#define CERT_NAME_BUFFER_CHARS 1024

/* WinHTTP timeout values are in milliseconds. */
#define DNS_TIMEOUT_MS 10000
#define CONNECT_TIMEOUT_MS 10000
#define SEND_TIMEOUT_MS 10000
#define RECEIVE_TIMEOUT_MS 10000

/* Text sent to the web server as the HTTP User-Agent value. */
#define HTTP_USER_AGENT L"TLS Certificate Viewer/1.0"

/* HTTP method used to start the HTTPS request. */
#define HTTP_METHOD L"GET"

/* Resource path requested from the server. */
#define HTTP_RESOURCE_PATH L"/"

#endif /* TASK53_CONFIG_H */
