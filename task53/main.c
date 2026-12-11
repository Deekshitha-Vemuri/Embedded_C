/*
    Task 53: TLS Certificate Information Viewer

    Build command (run from this folder in a Developer Command Prompt):
    cl /nologo /W4 /std:c17 /TC main.c /Fe:task53_tls_viewer.exe /link winhttp.lib crypt32.lib

    This program:
    1. Reads a hostname and port from the user.
    2. Opens an HTTPS connection using WinHTTP.
    3. Lets Windows perform its normal TLS certificate verification.
    4. Retrieves the server certificate after a successful HTTPS response.
    5. Displays certificate subject, issuer, validity dates, and verification status.
    6. Releases every certificate and WinHTTP handle.

    IMPORTANT:
    Certificate verification is never disabled in this program.
*/

#define UNICODE
#define _UNICODE

#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <stdio.h>
#include <wchar.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"

/* Stores certificate security flags reported by the WinHTTP callback. */
static volatile LONG g_secureFailureFlags = 0;

/*
    StatusCallback:
    Receives status notifications from WinHTTP.

    hInternet: Handle for the WinHTTP operation that generated the notification.
    dwContext: Application-defined context value supplied when the request was sent.
    dwInternetStatus: Type of status notification.
    lpvStatusInformation: Extra information for the notification, when available.
    dwStatusInformationLength: Size of the extra information, in bytes.
*/
static void CALLBACK StatusCallback(
    HINTERNET hInternet,
    DWORD_PTR dwContext,
    DWORD dwInternetStatus,
    LPVOID lpvStatusInformation,
    DWORD dwStatusInformationLength)
{
    (void)hInternet;
    (void)dwContext;

    if (dwInternetStatus == WINHTTP_CALLBACK_STATUS_SECURE_FAILURE &&
        lpvStatusInformation != NULL &&
        dwStatusInformationLength >= sizeof(DWORD))
    {
        DWORD failureFlags = *(DWORD *)lpvStatusInformation;
        InterlockedOr(&g_secureFailureFlags, (LONG)failureFlags);
    }
}

/*
    getServerInput:
    Reads input in the form hostname:port and separates the hostname and port.

    host: Output buffer that receives the hostname.
    hostCapacity: Number of WCHAR elements available in host.
    port: Output variable that receives the numeric port.

    Returns TRUE when the input is valid; otherwise returns FALSE.
*/
static BOOL getServerInput(WCHAR *host, DWORD hostCapacity, INTERNET_PORT *port)
{
    WCHAR input[INPUT_BUFFER_CHARS];
    WCHAR *colon = NULL;
    WCHAR *portText = NULL;
    WCHAR *endPointer = NULL;
    unsigned long parsedPort = 0;
    size_t inputLength = 0;
    size_t hostLength = 0;

    wprintf(L"Enter HTTPS server (example: example.com:443): ");

    if (fgetws(input, INPUT_BUFFER_CHARS, stdin) == NULL)
    {
        wprintf(L"[ERROR] Could not read input.\n");
        return FALSE;
    }

    inputLength = wcslen(input);

    while (inputLength > 0 &&
           (input[inputLength - 1] == L'\n' || input[inputLength - 1] == L'\r'))
    {
        input[inputLength - 1] = L'\0';
        inputLength--;
    }

    if (inputLength == 0)
    {
        wprintf(L"[ERROR] Server input cannot be empty.\n");
        return FALSE;
    }

    colon = wcschr(input, L':');

    if (colon == NULL || wcschr(colon + 1, L':') != NULL)
    {
        wprintf(L"[ERROR] Enter the server in hostname:port format. IPv6 input is not supported by this sample.\n");
        return FALSE;
    }

    hostLength = (size_t)(colon - input);
    portText = colon + 1;

    if (hostLength == 0 || hostLength >= hostCapacity || *portText == L'\0')
    {
        wprintf(L"[ERROR] Hostname or port is missing, or the hostname is too long.\n");
        return FALSE;
    }

    if (wcschr(portText, L' ') != NULL || wcschr(input, L' ') != NULL)
    {
        wprintf(L"[ERROR] Spaces are not allowed in the hostname or port.\n");
        return FALSE;
    }

    parsedPort = wcstoul(portText, &endPointer, 10);

    if (*endPointer != L'\0' || parsedPort == 0 || parsedPort > 65535)
    {
        wprintf(L"[ERROR] Port must be a number from 1 to 65535.\n");
        return FALSE;
    }

    if (wcsncpy_s(host, hostCapacity, input, hostLength) != 0)
    {
        wprintf(L"[ERROR] Could not copy the hostname.\n");
        return FALSE;
    }

    *port = (INTERNET_PORT)parsedPort;
    return TRUE;
}

/*
    initializeWinHttp:
    Creates the main WinHTTP session and applies timeout settings.

    session: Output variable that receives the WinHTTP session handle.

    Returns TRUE when the session is ready; otherwise returns FALSE.
*/
static BOOL initializeWinHttp(HINTERNET *session)
{
    *session = WinHttpOpen(
        HTTP_USER_AGENT,                 /* User-Agent string sent by WinHTTP. */
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, /* Use the Windows automatic proxy settings. */
        WINHTTP_NO_PROXY_NAME,           /* Do not provide a manual proxy name. */
        WINHTTP_NO_PROXY_BYPASS,         /* Do not provide a manual proxy bypass list. */
        0);                              /* Use synchronous WinHTTP operations. */

    if (*session == NULL)
    {
        wprintf(L"[ERROR] WinHttpOpen failed. Windows error: %lu\n", GetLastError());
        return FALSE;
    }

    if (!WinHttpSetTimeouts(
            *session,
            DNS_TIMEOUT_MS,              /* Maximum time to resolve the hostname. */
            CONNECT_TIMEOUT_MS,          /* Maximum time to connect to the server. */
            SEND_TIMEOUT_MS,             /* Maximum time to send the HTTP request. */
            RECEIVE_TIMEOUT_MS))         /* Maximum time to receive the response. */
    {
        wprintf(L"[ERROR] WinHttpSetTimeouts failed. Windows error: %lu\n", GetLastError());
        return FALSE;
    }

    return TRUE;
}

/*
    connectToServer:
    Creates a WinHTTP connection handle for the selected server.

    session: Existing WinHTTP session handle.
    host: Server hostname without a scheme, path, or port.
    port: Server port number.
    connection: Output variable that receives the connection handle.

    Returns TRUE when the connection handle is created; otherwise returns FALSE.
*/
static BOOL connectToServer(
    HINTERNET session,
    const WCHAR *host,
    INTERNET_PORT port,
    HINTERNET *connection)
{
    *connection = WinHttpConnect(
        session,                          /* Parent WinHTTP session handle. */
        host,                             /* Hostname only, such as example.com. */
        port,                             /* HTTPS server port, normally 443. */
        0);                               /* Reserved value; must be zero. */

    if (*connection == NULL)
    {
        wprintf(L"[ERROR] WinHttpConnect failed. Windows error: %lu\n", GetLastError());
        return FALSE;
    }

    return TRUE;
}

/*
    sendHttpsRequest:
    Creates a secure GET request, registers the certificate-failure callback,
    sends the request, and waits for the HTTP response headers.

    connection: Existing WinHTTP connection handle.
    request: Output variable that receives the request handle.

    Returns TRUE when an HTTP response is received; otherwise returns FALSE.
*/
static BOOL sendHttpsRequest(HINTERNET connection, HINTERNET *request)
{
    WINHTTP_STATUS_CALLBACK previousCallback = WINHTTP_INVALID_STATUS_CALLBACK;
    DWORD_PTR callbackContext = 0;

    *request = WinHttpOpenRequest(
        connection,                       /* Connection handle for the target server. */
        HTTP_METHOD,                      /* HTTP method, GET for this viewer. */
        HTTP_RESOURCE_PATH,               /* Resource path requested from the server. */
        NULL,                             /* Use the default HTTP version. */
        WINHTTP_NO_REFERER,               /* This request has no referring page. */
        WINHTTP_DEFAULT_ACCEPT_TYPES,     /* Accept the default response content types. */
        WINHTTP_FLAG_SECURE);             /* Require HTTPS and TLS for this request. */

    if (*request == NULL)
    {
        wprintf(L"[ERROR] WinHttpOpenRequest failed. Windows error: %lu\n", GetLastError());
        return FALSE;
    }

    SetLastError(ERROR_SUCCESS);
    previousCallback = WinHttpSetStatusCallback(
        *request,                         /* Register the callback on this request handle. */
        StatusCallback,                   /* Function that receives WinHTTP notifications. */
        WINHTTP_CALLBACK_FLAG_SECURE_FAILURE, /* Request TLS certificate failure notifications. */
        0);                               /* Reserved value; must be zero. */

    /* WINHTTP_INVALID_STATUS_CALLBACK can mean there was no old callback. */
    if (previousCallback == WINHTTP_INVALID_STATUS_CALLBACK && GetLastError() != ERROR_SUCCESS)
    {
        wprintf(L"[ERROR] WinHttpSetStatusCallback failed. Windows error: %lu\n", GetLastError());
        return FALSE;
    }

    if (!WinHttpSendRequest(
            *request,                     /* Request handle created above. */
            WINHTTP_NO_ADDITIONAL_HEADERS,/* No extra HTTP headers are required. */
            0,                            /* No extra header characters are supplied. */
            WINHTTP_NO_REQUEST_DATA,      /* GET request has no body data. */
            0,                            /* Request body length is zero. */
            0,                            /* Total request body length is zero. */
            callbackContext))             /* Application callback context value. */
    {
        DWORD errorCode = GetLastError();
        wprintf(L"[ERROR] WinHttpSendRequest failed. Windows error: %lu\n", errorCode);
        return FALSE;
    }

    if (!WinHttpReceiveResponse(
            *request,                     /* Request handle that was sent. */
            NULL))                        /* Reserved parameter; must be NULL. */
    {
        DWORD errorCode = GetLastError();
        wprintf(L"[ERROR] WinHttpReceiveResponse failed. Windows error: %lu\n", errorCode);
        return FALSE;
    }

    return TRUE;
}

/*
    getCertificateContext:
    Retrieves a copy of the server certificate from the completed HTTPS request.

    request: WinHTTP request handle with an established HTTPS connection.
    certificate: Output variable that receives the certificate context pointer.

    Returns TRUE when the certificate is retrieved; otherwise returns FALSE.
*/
static BOOL getCertificateContext(HINTERNET request, PCCERT_CONTEXT *certificate)
{
    DWORD bufferLength = sizeof(*certificate);

    *certificate = NULL;

    if (!WinHttpQueryOption(
            request,                       /* Request handle for the HTTPS connection. */
            WINHTTP_OPTION_SERVER_CERT_CONTEXT, /* Ask for the server certificate context. */
            certificate,                   /* Address where WinHTTP stores the certificate pointer. */
            &bufferLength))                /* Size of the output pointer buffer. */
    {
        wprintf(L"[ERROR] Could not retrieve the server certificate. Windows error: %lu\n", GetLastError());
        return FALSE;
    }

    if (*certificate == NULL)
    {
        wprintf(L"[ERROR] WinHTTP returned an empty certificate context.\n");
        return FALSE;
    }

    return TRUE;
}

/*
    printCertificateName:
    Reads and prints one name field from the certificate.

    certificate: Certificate context to read.
    nameType: Certificate name format requested from Windows.
    label: Text printed before the name.
*/
static void printCertificateName(
    PCCERT_CONTEXT certificate,
    DWORD nameType,
    const WCHAR *label)
{
    WCHAR name[CERT_NAME_BUFFER_CHARS];
    DWORD charactersWritten = 0;

    charactersWritten = CertGetNameStringW(
        certificate,                      /* Certificate that contains the name. */
        nameType,                         /* Requested name format, such as subject or issuer. */
        0,                                /* No special name-format flags are required. */
        NULL,                             /* No extra type-specific information is required. */
        name,                             /* Output buffer for the readable name. */
        CERT_NAME_BUFFER_CHARS);          /* Number of WCHAR elements in the output buffer. */

    if (charactersWritten == 0)
    {
        wprintf(L"%ls: [Could not read this field]\n", label);
        return;
    }

    wprintf(L"%ls: %ls\n", label, name);
}

/*
    printCertificateDate:
    Converts a certificate FILETIME value to a readable UTC date and time.

    label: Text printed before the date.
    fileTime: Certificate date value to convert.
*/
static void printCertificateDate(const WCHAR *label, const FILETIME *fileTime)
{
    SYSTEMTIME dateTime;

    if (!FileTimeToSystemTime(
            fileTime,                      /* Certificate date stored as FILETIME. */
            &dateTime))                    /* Output structure for the converted date and time. */
    {
        wprintf(L"%ls: [Date conversion failed. Windows error: %lu]\n", label, GetLastError());
        return;
    }

    wprintf(
        L"%ls: %04u-%02u-%02u %02u:%02u:%02u UTC\n",
        label,
        dateTime.wYear,
        dateTime.wMonth,
        dateTime.wDay,
        dateTime.wHour,
        dateTime.wMinute,
        dateTime.wSecond);
}

/*
    verifyCertificate:
    Builds a certificate chain and checks the SSL server policy for the hostname.

    certificate: Server certificate context to verify.
    host: Hostname entered by the user; SSL policy checks it against the certificate.
    chainOutput: Output variable that receives the built certificate chain.

    Returns TRUE when the chain and SSL hostname policy are valid; otherwise FALSE.
    The caller must release a returned chain with CertFreeCertificateChain.
*/
static BOOL verifyCertificate(
    PCCERT_CONTEXT certificate,
    const WCHAR *host,
    PCCERT_CHAIN_CONTEXT *chainOutput)
{
    CERT_CHAIN_PARA chainParameters;
    CERT_CHAIN_POLICY_PARA policyParameters;
    CERT_CHAIN_POLICY_STATUS policyStatus;
    SSL_EXTRA_CERT_CHAIN_POLICY_PARA sslParameters;
    LPSTR serverAuthUsage[1];
    BOOL policyCallSucceeded = FALSE;

    *chainOutput = NULL;
    ZeroMemory(&chainParameters, sizeof(chainParameters));
    ZeroMemory(&policyParameters, sizeof(policyParameters));
    ZeroMemory(&policyStatus, sizeof(policyStatus));
    ZeroMemory(&sslParameters, sizeof(sslParameters));

    serverAuthUsage[0] = (LPSTR)szOID_PKIX_KP_SERVER_AUTH;

    chainParameters.cbSize = sizeof(chainParameters);
    chainParameters.RequestedUsage.dwType = USAGE_MATCH_TYPE_AND;
    chainParameters.RequestedUsage.Usage.cUsageIdentifier = 1;
    chainParameters.RequestedUsage.Usage.rgpszUsageIdentifier = serverAuthUsage;

    if (!CertGetCertificateChain(
            NULL,                           /* Use the default Windows chain engine. */
            certificate,                    /* Server certificate to build the chain for. */
            NULL,                           /* Use the current system time for verification. */
            NULL,                           /* No additional certificate store is supplied. */
            &chainParameters,               /* Require the server-authentication certificate usage. */
            0,                              /* Use default chain-building flags. */
            NULL,                           /* Reserved parameter; must be NULL. */
            chainOutput))                   /* Receives the created certificate chain. */
    {
        wprintf(L"[ERROR] Certificate chain building failed. Windows error: %lu\n", GetLastError());
        return FALSE;
    }

    sslParameters.cbSize = sizeof(sslParameters);
    sslParameters.dwAuthType = AUTHTYPE_SERVER;
    sslParameters.fdwChecks = 0;
    sslParameters.pwszServerName = (LPWSTR)host;

    policyParameters.cbSize = sizeof(policyParameters);
    policyParameters.pvExtraPolicyPara = &sslParameters;

    policyStatus.cbSize = sizeof(policyStatus);

    policyCallSucceeded = CertVerifyCertificateChainPolicy(
        CERT_CHAIN_POLICY_SSL,             /* Apply the SSL server certificate policy. */
        *chainOutput,                       /* Chain that was built above. */
        &policyParameters,                  /* Includes the hostname to verify. */
        &policyStatus);                     /* Receives the policy result and error code. */

    if (!policyCallSucceeded)
    {
        wprintf(L"[ERROR] SSL certificate policy check could not run. Windows error: %lu\n", GetLastError());
        return FALSE;
    }

    if (policyStatus.dwError != 0)
    {
        wprintf(L"[INFO] SSL certificate policy failed. Certificate error: 0x%08lX\n",
                policyStatus.dwError);
        return FALSE;
    }

    return TRUE;
}

/*
    displayCertificateInfo:
    Prints the certificate fields and the final verification result.

    certificate: Certificate context containing the server certificate.
    verificationSucceeded: TRUE when the explicit chain and SSL policy checks pass.
*/
static void displayCertificateInfo(
    PCCERT_CONTEXT certificate,
    BOOL verificationSucceeded)
{
    wprintf(L"\n========== SERVER CERTIFICATE ==========\n");

    printCertificateName(
        certificate,                       /* Certificate to read. */
        CERT_NAME_SIMPLE_DISPLAY_TYPE,     /* Readable subject name format. */
        L"Subject");                       /* Output label. */

    printCertificateName(
        certificate,                       /* Certificate to read. */
        CERT_NAME_RDN_TYPE,                /* Full issuer distinguished name format. */
        L"Issuer");                        /* Output label. */

    printCertificateDate(
        L"Valid from",                     /* Label for the start date. */
        &certificate->pCertInfo->NotBefore);/* Certificate start date. */

    printCertificateDate(
        L"Valid until",                    /* Label for the expiry date. */
        &certificate->pCertInfo->NotAfter); /* Certificate expiry date. */

    wprintf(L"Verification status: %ls\n",
            verificationSucceeded ? L"VALID" : L"FAILED");
    wprintf(L"=======================================\n");
}

/*
    cleanupResources:
    Releases the certificate, certificate chain, and WinHTTP handles.

    certificate: Certificate context to release, or NULL.
    chain: Certificate chain context to release, or NULL.
    request: WinHTTP request handle to close, or NULL.
    connection: WinHTTP connection handle to close, or NULL.
    session: WinHTTP session handle to close, or NULL.
*/
static void cleanupResources(
    PCCERT_CONTEXT certificate,
    PCCERT_CHAIN_CONTEXT chain,
    HINTERNET request,
    HINTERNET connection,
    HINTERNET session)
{
    if (certificate != NULL)
    {
        CertFreeCertificateContext(certificate);
    }

    if (chain != NULL)
    {
        CertFreeCertificateChain(chain);
    }

    if (request != NULL)
    {
        WinHttpCloseHandle(request);
    }

    if (connection != NULL)
    {
        WinHttpCloseHandle(connection);
    }

    if (session != NULL)
    {
        WinHttpCloseHandle(session);
    }
}

/*
    wmain:
    Main program entry point. It controls the complete program flow.

    Returns 0 when the certificate is valid; otherwise returns 1.
*/
int wmain(void)
{
    WCHAR host[HOST_BUFFER_CHARS] = { 0 };
    INTERNET_PORT port = 0;
    HINTERNET session = NULL;
    HINTERNET connection = NULL;
    HINTERNET request = NULL;
    PCCERT_CONTEXT certificate = NULL;
    PCCERT_CHAIN_CONTEXT certificateChain = NULL;
    BOOL verificationSucceeded = FALSE;
    BOOL operationSucceeded = FALSE;
    LONG callbackFailureFlags = 0;

    wprintf(L"\nTLS Certificate Information Viewer\n");
    wprintf(L"----------------------------------\n");

    if (!getServerInput(host, HOST_BUFFER_CHARS, &port))
    {
        goto cleanup;
    }

    wprintf(L"\n[INFO] Connecting to %ls:%u using HTTPS...\n", host, (unsigned int)port);

    if (!initializeWinHttp(&session))
    {
        goto cleanup;
    }

    if (!connectToServer(session, host, port, &connection))
    {
        goto cleanup;
    }

    if (!sendHttpsRequest(connection, &request))
    {
        callbackFailureFlags = InterlockedCompareExchange(&g_secureFailureFlags, 0, 0);

        if (callbackFailureFlags != 0)
        {
            wprintf(L"[SECURITY] Windows reported TLS certificate failure flags: 0x%08lX\n",
                    (DWORD)callbackFailureFlags);
            wprintf(L"[SECURITY] The certificate was not accepted. Verification was not bypassed.\n");
        }
        else
        {
            wprintf(L"[INFO] The HTTPS request did not complete, so certificate details may not be available.\n");
        }

        goto cleanup;
    }

    wprintf(L"[INFO] HTTPS response received. WinHTTP accepted the TLS connection.\n");

    if (!getCertificateContext(request, &certificate))
    {
        goto cleanup;
    }

    verificationSucceeded = verifyCertificate(certificate, host, &certificateChain);
    displayCertificateInfo(certificate, verificationSucceeded);

    operationSucceeded = verificationSucceeded;

cleanup:
    cleanupResources(
        certificate,                       /* Certificate context returned by WinHTTP. */
        certificateChain,                  /* Chain created by the certificate verification API. */
        request,                           /* HTTP request handle. */
        connection,                        /* Server connection handle. */
        session);                          /* Main WinHTTP session handle. */

    wprintf(L"\n[INFO] All acquired resources have been released.\n");

    return operationSucceeded ? 0 : 1;
}
