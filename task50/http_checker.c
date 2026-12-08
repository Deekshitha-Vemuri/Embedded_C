/*
    TASK 50 - HTTP STATUS CHECKER


    cl /nologo /W4 /std:c17 /TC http_checker.c /link Winhttp.lib

    Description:
    1. Ask the user to enter a website URL.
    2. Validate and parse the URL.
    3. Create a WinHTTP session and connect to the server.
    4. Send an HTTP GET request.
    5. Retrieve the HTTP status code.
    6. Read a maximum of 4096 response bytes.
    7. Measure the request duration.
    8. Close all WinHTTP handles.

    Note:
    This program counts response bytes. It does not parse JSON.
*/

#include <windows.h>
#include <winhttp.h>

#include <stdio.h>
#include <wchar.h>
#include <wctype.h>

/* -------------------- CONFIGURATION -------------------- */

#define MAX_URL_LENGTH       2048
#define MAX_HOST_LENGTH      2048
#define MAX_PATH_LENGTH      2048
#define MAX_RESPONSE_BYTES   4096

#define DNS_TIMEOUT_MS       10000
#define CONNECT_TIMEOUT_MS  10000
#define SEND_TIMEOUT_MS     15000
#define RECEIVE_TIMEOUT_MS  15000

#define USER_AGENT L"Task50HttpChecker/1.0"

/* -------------------- URL INFORMATION -------------------- */

typedef struct
{
    WCHAR host[MAX_HOST_LENGTH];

    WCHAR requestPath[MAX_PATH_LENGTH];

    INTERNET_PORT port;

    BOOL isHttps;

} URL_INFO;

/* -------------------- FUNCTION DECLARATIONS -------------------- */

BOOL ParseUrl(
    const WCHAR* url,
    URL_INFO* urlInfo,
    DWORD* errorCode
);

const WCHAR* GetHttpStatusText(DWORD statusCode);

void PrintWinHttpError(DWORD errorCode);

/* -------------------- URL PARSING -------------------- */

BOOL ParseUrl(
    const WCHAR* url,
    URL_INFO* urlInfo,
    DWORD* errorCode
)
{
    URL_COMPONENTS components = { 0 };

    DWORD pathLength;
    DWORD extraLength;
    DWORD i;

    DWORD requestLength = 0;

    /* Check whether the required input is available. */

    if (url == NULL || urlInfo == NULL || errorCode == NULL)
    {
        return FALSE;
    }

    *errorCode = ERROR_WINHTTP_INVALID_URL;

    /* Reject spaces and control characters in the URL. */

    for (i = 0; url[i] != L'\0'; i++)
    {
        if (iswspace(url[i]) || url[i] < 0x20)
        {
            return FALSE;
        }
    }

    /* Initialize the URL_COMPONENTS structure. */

    components.dwStructSize = sizeof(components);

    /*
        NULL pointers mean that WinHTTP will return pointers
        into the original URL string.

        Non-zero lengths tell WinHTTP which components to extract.
    */

    components.dwSchemeLength = (DWORD)-1;
    components.dwHostNameLength = (DWORD)-1;
    components.dwUrlPathLength = (DWORD)-1;
    components.dwExtraInfoLength = (DWORD)-1;

    /* Extract the URL components. */

    if (!WinHttpCrackUrl(
        url,                    // Complete URL entered by the user.
        0,                      // 0 means the URL is null-terminated.
        ICU_REJECT_USERPWD,     // Reject URLs containing username/password.
        &components             // Receives the extracted URL components.
    ))
    {
        *errorCode = GetLastError();
        return FALSE;
    }

    /* Accept only HTTP and HTTPS URLs. */

    if (components.nScheme != INTERNET_SCHEME_HTTP &&
        components.nScheme != INTERNET_SCHEME_HTTPS)
    {
        return FALSE;
    }

    /* A hostname and valid port are required. */

    if (components.dwHostNameLength == 0 ||
        components.dwHostNameLength >= MAX_HOST_LENGTH ||
        components.nPort == 0)
    {
        return FALSE;
    }

    /* Store the hostname in our own buffer. */

    wmemcpy(
        urlInfo->host,
        components.lpszHostName,
        components.dwHostNameLength
    );

    urlInfo->host[components.dwHostNameLength] = L'\0';

    /* Store the port number. */

    urlInfo->port = components.nPort;

    /* Remember whether the request must use HTTPS. */

    urlInfo->isHttps =
        (components.nScheme == INTERNET_SCHEME_HTTPS);

    /*
        Build the request path.

        The request path contains:
        - URL path
        - Query string, if present

        The fragment (#...) is not sent to the server.
    */

    pathLength = components.dwUrlPathLength;
    extraLength = components.dwExtraInfoLength;

    /* Use "/" when the URL does not contain a path. */

    if (pathLength == 0)
    {
        urlInfo->requestPath[0] = L'/';
        requestLength = 1;
    }
    else
    {
        if (pathLength >= MAX_PATH_LENGTH)
        {
            return FALSE;
        }

        wmemcpy(
            urlInfo->requestPath,
            components.lpszUrlPath,
            pathLength
        );

        requestLength = pathLength;
    }

    /*
        Append query information.

        Extra information may contain a query and/or fragment.
        Stop copying when we reach '#'.
    */

    if (components.lpszExtraInfo != NULL && extraLength > 0)
    {
        DWORD queryLength = 0;

        while (queryLength < extraLength &&
               components.lpszExtraInfo[queryLength] != L'#')
        {
            queryLength++;
        }

        if (requestLength + queryLength >= MAX_PATH_LENGTH)
        {
            return FALSE;
        }

        if (queryLength > 0)
        {
            wmemcpy(
                urlInfo->requestPath + requestLength,
                components.lpszExtraInfo,
                queryLength
            );

            requestLength += queryLength;
        }
    }

    urlInfo->requestPath[requestLength] = L'\0';

    return TRUE;
}

/* -------------------- HTTP STATUS DESCRIPTION -------------------- */

const WCHAR* GetHttpStatusText(DWORD statusCode)
{
    switch (statusCode)
    {
        case 200: return L"OK";
        case 201: return L"Created";
        case 204: return L"No Content";

        case 301: return L"Moved Permanently";
        case 302: return L"Found";
        case 304: return L"Not Modified";

        case 400: return L"Bad Request";
        case 401: return L"Unauthorized";
        case 403: return L"Forbidden";
        case 404: return L"Not Found";
        case 405: return L"Method Not Allowed";
        case 429: return L"Too Many Requests";

        case 500: return L"Internal Server Error";
        case 502: return L"Bad Gateway";
        case 503: return L"Service Unavailable";
        case 504: return L"Gateway Timeout";

        default: return L"Other HTTP Status";
    }
}

/* -------------------- WINHTTP ERROR DESCRIPTION -------------------- */

void PrintWinHttpError(DWORD errorCode)
{
    wprintf(L"\nRequest failed.\n");
    wprintf(L"Windows / WinHTTP Error: %lu\n", errorCode);

    switch (errorCode)
    {
        case ERROR_WINHTTP_NAME_NOT_RESOLVED:
            wprintf(L"Reason: The hostname could not be resolved.\n");
            break;

        case ERROR_WINHTTP_CANNOT_CONNECT:
            wprintf(L"Reason: Could not connect to the server.\n");
            break;

        case ERROR_WINHTTP_TIMEOUT:
            wprintf(L"Reason: The operation timed out.\n");
            break;

        case ERROR_WINHTTP_SECURE_FAILURE:
            wprintf(L"Reason: HTTPS certificate or security validation failed.\n");
            break;

        case ERROR_WINHTTP_INVALID_URL:
            wprintf(L"Reason: The URL is invalid.\n");
            break;

        default:
            wprintf(L"Reason: Another Windows or WinHTTP error occurred.\n");
            break;
    }
}

/* -------------------- MAIN FUNCTION -------------------- */

int wmain(void)
{
    WCHAR url[MAX_URL_LENGTH];

    URL_INFO urlInfo = { 0 };

    HINTERNET hSession = NULL;
    HINTERNET hConnect = NULL;
    HINTERNET hRequest = NULL;

    DWORD errorCode = ERROR_SUCCESS;

    DWORD statusCode = 0;
    DWORD statusBufferLength = sizeof(statusCode);

    DWORD totalBytesRead = 0;
    DWORD bytesRead = 0;

    char responseBuffer[MAX_RESPONSE_BYTES];

    LARGE_INTEGER frequency;
    LARGE_INTEGER startTime;
    LARGE_INTEGER endTime;

    double durationMs = 0.0;

    BOOL requestSucceeded = FALSE;
    BOOL timerStarted = FALSE;

    int inputLength;

    wprintf(L"\n========================================\n");
    wprintf(L"          HTTP STATUS CHECKER\n");
    wprintf(L"========================================\n");

    /* Ask the user to enter a URL. */

    while (TRUE)
    {
        wprintf(L"\nEnter website/API URL: ");

        if (fgetws(url, MAX_URL_LENGTH, stdin) == NULL)
        {
            wprintf(L"\nCould not read URL input.\n");
            return 1;
        }

        /* Remove newline characters from the input. */

        inputLength = (int)wcslen(url);

        while (inputLength > 0 &&
               (url[inputLength - 1] == L'\n' ||
                url[inputLength - 1] == L'\r'))
        {
            url[inputLength - 1] = L'\0';
            inputLength--;
        }

        /* Reject empty input. */

        if (inputLength == 0)
        {
            wprintf(L"URL cannot be empty. Please try again.\n");
            continue;
        }

        /* Parse and validate the URL. */

        if (!ParseUrl(url, &urlInfo, &errorCode))
        {
            wprintf(L"Invalid URL. Enter a valid HTTP or HTTPS URL.\n");

            if (errorCode != ERROR_WINHTTP_INVALID_URL)
            {
                PrintWinHttpError(errorCode);
            }

            continue;
        }

        break;
    }

    wprintf(L"\nURL accepted.\n");

    wprintf(L"Hostname    : %ls\n", urlInfo.host);
    wprintf(L"Port        : %u\n", (unsigned int)urlInfo.port);
    wprintf(L"Request Path: %ls\n", urlInfo.requestPath);

    wprintf(L"\nConnecting to server...\n");

    /* Check whether the high-resolution timer is available. */

    if (!QueryPerformanceFrequency(&frequency))
    {
        errorCode = GetLastError();
        PrintWinHttpError(errorCode);
        goto cleanup;
    }

    /* Create a WinHTTP session. */

    hSession = WinHttpOpen(
        USER_AGENT,                     // Identifies our application to the server.
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, // Uses the Windows default proxy settings.
        WINHTTP_NO_PROXY_NAME,          // No custom proxy server is provided.
        WINHTTP_NO_PROXY_BYPASS,        // No custom proxy bypass list is provided.
        0                               // Use synchronous operation.
    );

    if (hSession == NULL)
    {
        errorCode = GetLastError();
        PrintWinHttpError(errorCode);
        goto cleanup;
    }

    /* Configure network timeouts. */

    if (!WinHttpSetTimeouts(
        hSession,             // Session whose timeout settings we configure.
        DNS_TIMEOUT_MS,      // Maximum DNS resolution time in milliseconds.
        CONNECT_TIMEOUT_MS,  // Maximum connection time in milliseconds.
        SEND_TIMEOUT_MS,     // Maximum request sending time in milliseconds.
        RECEIVE_TIMEOUT_MS   // Maximum response receiving time in milliseconds.
    ))
    {
        errorCode = GetLastError();
        PrintWinHttpError(errorCode);
        goto cleanup;
    }

    /* Create a connection handle for the server. */

    hConnect = WinHttpConnect(
        hSession,          // Session handle created by WinHttpOpen().
        urlInfo.host,      // Hostname extracted from the URL.
        urlInfo.port,      // Port extracted from the URL.
        0                  // Reserved parameter; must be zero.
    );

    if (hConnect == NULL)
    {
        errorCode = GetLastError();
        PrintWinHttpError(errorCode);
        goto cleanup;
    }

    /* Create the HTTP GET request. */

    hRequest = WinHttpOpenRequest(
        hConnect,                         // Connection handle for the target server.
        L"GET",                           // HTTP method used to retrieve data.
        urlInfo.requestPath,              // Path and query string, not the full URL.
        NULL,                             // NULL selects the default HTTP version.
        WINHTTP_NO_REFERER,               // No referrer URL is supplied.
        WINHTTP_DEFAULT_ACCEPT_TYPES,     // Accept the default content types.
        urlInfo.isHttps ? WINHTTP_FLAG_SECURE : 0 // Enable TLS for HTTPS URLs.
    );

    if (hRequest == NULL)
    {
        errorCode = GetLastError();
        PrintWinHttpError(errorCode);
        goto cleanup;
    }

    /* Start measuring the HTTP operation. */

    if (!QueryPerformanceCounter(&startTime))
    {
        errorCode = GetLastError();
        PrintWinHttpError(errorCode);
        goto cleanup;
    }

    timerStarted = TRUE;

    /* Send the GET request. */

    if (!WinHttpSendRequest(
        hRequest,                 // Request handle created by WinHttpOpenRequest().
        WINHTTP_NO_ADDITIONAL_HEADERS, // No extra HTTP headers are added.
        0,                        // Header length is zero because no headers are added.
        WINHTTP_NO_REQUEST_DATA,  // GET request has no request body.
        0,                        // Optional request body length is zero.
        0,                        // Total request body length is zero.
        0                         // Context value is unused in synchronous mode.
    ))
    {
        errorCode = GetLastError();
        PrintWinHttpError(errorCode);
        goto cleanup;
    }

    /* Receive the response headers. */

    if (!WinHttpReceiveResponse(
        hRequest,   // Request handle containing the server response.
        NULL        // Reserved parameter; must be NULL.
    ))
    {
        errorCode = GetLastError();
        PrintWinHttpError(errorCode);
        goto cleanup;
    }

    /* Retrieve the numeric HTTP status code. */

    if (!WinHttpQueryHeaders(
        hRequest,   // Request handle containing the response headers.
        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, // Request numeric status.
        WINHTTP_HEADER_NAME_BY_INDEX, // No specific header name is required.
        &statusCode, // Buffer where the numeric status code is stored.
        &statusBufferLength, // Size of the status code buffer in bytes.
        WINHTTP_NO_HEADER_INDEX // We are not selecting a header by index.
    ))
    {
        errorCode = GetLastError();
        PrintWinHttpError(errorCode);
        goto cleanup;
    }

    /* Read the response body without exceeding the buffer limit. */

    while (totalBytesRead < MAX_RESPONSE_BYTES)
    {
        DWORD remainingBytes =
            MAX_RESPONSE_BYTES - totalBytesRead;

        bytesRead = 0;

        if (!WinHttpReadData(
            hRequest,                       // Request handle containing the response body.
            responseBuffer + totalBytesRead, // Next free position in our response buffer.
            remainingBytes,                 // Maximum bytes allowed in this read.
            &bytesRead                      // Receives the actual number of bytes read.
        ))
        {
            errorCode = GetLastError();
            PrintWinHttpError(errorCode);
            goto cleanup;
        }

        /* Zero bytes means that the response body has ended. */

        if (bytesRead == 0)
        {
            break;
        }

        totalBytesRead += bytesRead;
    }

    /* Stop measuring the HTTP operation. */

    if (QueryPerformanceCounter(&endTime))
    {
        durationMs =
            ((double)(endTime.QuadPart - startTime.QuadPart) * 1000.0)
            / (double)frequency.QuadPart;
    }
    else
    {
        timerStarted = FALSE;
    }

    requestSucceeded = TRUE;

    /* Display the final result. */

    wprintf(L"\n========================================\n");
    wprintf(L"             HTTP RESULT\n");
    wprintf(L"========================================\n");

    wprintf(L"URL           : %ls\n", url);

    wprintf(
        L"HTTP Status   : %lu %ls\n",
        statusCode,
        GetHttpStatusText(statusCode)
    );

    if (timerStarted)
    {
        wprintf(L"Duration      : %.2f ms\n", durationMs);
    }
    else
    {
        wprintf(L"Duration      : Not available\n");
    }

    wprintf(
        L"Response Bytes: %lu\n",
        totalBytesRead
    );

    if (totalBytesRead == MAX_RESPONSE_BYTES)
    {
        wprintf(L"Note          : Reading stopped at the 4096-byte limit.\n");
    }
    else
    {
        wprintf(L"Note          : Response body reading completed.\n");
    }

    wprintf(L"\nHTTP request completed.\n");

cleanup:

    /* Close handles in reverse order of creation. */

    if (hRequest != NULL)
    {
        WinHttpCloseHandle(hRequest);
    }

    if (hConnect != NULL)
    {
        WinHttpCloseHandle(hConnect);
    }

    if (hSession != NULL)
    {
        WinHttpCloseHandle(hSession);
    }

    if (!requestSucceeded)
    {
        wprintf(L"\nHTTP request was not completed successfully.\n");
        return 1;
    }

    return 0;
}
