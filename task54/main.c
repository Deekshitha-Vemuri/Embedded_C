
/*
Build command (run from the task54 folder):

cl /nologo /W4 /std:c17 /TC main.c /Fe:task54_service_monitor.exe /link Advapi32.lib
*/

/* Standard input and output functions */
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>  
/* Windows API declarations */
#include <windows.h>
#include <errno.h>
/* Application configuration */
#include "config.h"
/* Shared shutdown flag */
static volatile LONG g_stopRequested = 0;
/*
Function: getServiceName
Purpose : Read the Windows service name from the user.
*/
BOOL getServiceName(WCHAR serviceName[], DWORD bufferSize)
{
    wprintf(L"Enter Windows service name: ");

    /* Read the service name from standard input */
    if (fgetws(serviceName, (int)bufferSize, stdin) == NULL)
    {
        wprintf(L"Error: Unable to read service name.\n");
        return FALSE;
    }

    /* Find and remove the newline character */
    WCHAR *newline = wcschr(serviceName, L'\n');

    if (newline != NULL)
    {
        *newline = L'\0';
    }

    /* Reject an empty service name */
    if (serviceName[0] == L'\0')
    {
        wprintf(L"Error: Service name cannot be empty.\n");
        return FALSE;
    }

    return TRUE;
}

/*
Function: getPollingInterval
Purpose : Read and validate the polling interval.
*/
BOOL getPollingInterval(DWORD *pollingIntervalSeconds)
{
    WCHAR input[32];
    WCHAR *endptr;
    unsigned long value;

    wprintf(L"Enter polling interval in seconds: ");

    /* Read interval text from the user */
    if (fgetws(input, 32, stdin) == NULL)
    {
        wprintf(L"Error: Unable to read polling interval.\n");
        return FALSE;
    }

    /* Reject empty input */
    if (input[0] == L'\n' || input[0] == L'\0')
    {
        wprintf(L"Error: Polling interval cannot be empty.\n");
        return FALSE;
    }

    /* Convert text into an unsigned integer */
    errno = 0;
    value = wcstoul(input, &endptr, 10);

    /* Check conversion range error */
    if (errno == ERANGE)
    {
        wprintf(L"Error: Polling interval is too large.\n");
        return FALSE;
    }

    /* Reject input that does not begin with a number */
    if (endptr == input)
    {
        wprintf(L"Error: Please enter a valid number.\n");
        return FALSE;
    }

    /* Allow only trailing whitespace after the number */
    while (*endptr == L' ' || *endptr == L'\t' ||
           *endptr == L'\n' || *endptr == L'\r')
    {
        endptr++;
    }

    if (*endptr != L'\0')
    {
        wprintf(L"Error: Invalid characters in polling interval.\n");
        return FALSE;
    }

    /* Validate the application-defined interval range */
    if (value < MIN_POLL_INTERVAL_SECONDS ||
        value > MAX_POLL_INTERVAL_SECONDS)
    {
        wprintf(L"Error: Interval must be between %d and %d seconds.\n",
                MIN_POLL_INTERVAL_SECONDS,
                MAX_POLL_INTERVAL_SECONDS);
        return FALSE;
    }

    /* Store the validated interval */
    *pollingIntervalSeconds = (DWORD)value;

    return TRUE;
}


/*
Function: openServiceManager
Purpose : Open a connection to the local Service Control Manager.
*/
SC_HANDLE openServiceManager(void)
{
    SC_HANDLE scmHandle = NULL;

    /* Connect to the local SCM with connection-only permission */
    scmHandle = OpenSCManagerW(
        NULL,               /* Local computer */
        NULL,               /* Default service database */
        SC_MANAGER_CONNECT  /* Only connect to SCM */
    );

    /* Check whether the SCM connection succeeded */
    if (scmHandle == NULL)
    {
        DWORD errorCode = GetLastError();

        wprintf(L"Error: Unable to open Service Control Manager.\n");
        wprintf(L"Windows error code: %lu\n", errorCode);

        return NULL;
    }

    return scmHandle;
}

/*
Function: openRequestedService
Purpose : Open the requested Windows service for status queries.
*/
SC_HANDLE openRequestedService(
    SC_HANDLE scmHandle,
    const WCHAR serviceName[]
)
{
    SC_HANDLE serviceHandle = NULL;

    /* Open the service with status-query permission */
    serviceHandle = OpenServiceW(
        scmHandle,              /* Existing SCM handle */
        serviceName,            /* Internal service name */
        SERVICE_QUERY_STATUS    /* Read-only status permission */
    );

    /* Check whether the service was opened successfully */
    if (serviceHandle == NULL)
{
    DWORD errorCode = GetLastError();

    if (errorCode == ERROR_SERVICE_DOES_NOT_EXIST)
    {
        wprintf(L"Error: Service '%ls' does not exist.\n",
                serviceName);
    }
    else if (errorCode == ERROR_ACCESS_DENIED)
    {
        wprintf(L"Error: Access denied while opening service.\n");
    }
    else
    {
        wprintf(L"Unable to open service. Error: %lu\n",
                errorCode);
    }

    return NULL;
}

    return serviceHandle;
}

/*
Function: queryServiceStatus
Purpose : Retrieve the current status of a Windows service.
*/
BOOL queryServiceStatus(
    SC_HANDLE serviceHandle,
    SERVICE_STATUS_PROCESS *status
)
{
    DWORD bytesNeeded = 0;

    /* Query the current service status */
    if (!QueryServiceStatusEx(
            serviceHandle,                  /* Service handle */
            SC_STATUS_PROCESS_INFO,          /* Request process status */
            (LPBYTE)status,                  /* Output structure buffer */
            sizeof(SERVICE_STATUS_PROCESS),  /* Buffer size */
            &bytesNeeded                     /* Required buffer size */
        ))
    {
        DWORD errorCode = GetLastError();

        wprintf(L"Error: Unable to query service status.\n");
        wprintf(L"Windows error code: %lu\n", errorCode);

        return FALSE;
    }

    return TRUE;
}

/*
Function: getServiceStateName
Purpose : Convert a Windows service state into readable text.
*/
const WCHAR *getServiceStateName(DWORD serviceState)
{
    switch (serviceState)
    {
        case SERVICE_STOPPED:
            return L"STOPPED";

        case SERVICE_START_PENDING:
            return L"START_PENDING";

        case SERVICE_STOP_PENDING:
            return L"STOP_PENDING";

        case SERVICE_RUNNING:
            return L"RUNNING";

        case SERVICE_CONTINUE_PENDING:
            return L"CONTINUE_PENDING";

        case SERVICE_PAUSE_PENDING:
            return L"PAUSE_PENDING";

        case SERVICE_PAUSED:
            return L"PAUSED";

        default:
            return L"UNKNOWN";
    }
}

/*
Function: logStatusChange
Purpose : Display a service state transition with a timestamp.
*/
void logStatusChange(
    const WCHAR *serviceName,
    DWORD previousState,
    DWORD currentState
)
{
    SYSTEMTIME localTime;

    /* Retrieve the current local time */
    GetLocalTime(&localTime);

    /* Display the service state transition */
    wprintf(
        L"[%02u:%02u:%02u] %ls : %ls -> %ls\n",
        (unsigned)localTime.wHour,
        (unsigned)localTime.wMinute,
        (unsigned)localTime.wSecond,
        serviceName,
        getServiceStateName(previousState),
        getServiceStateName(currentState)
    );
}

/*
Function: monitorService
Purpose : Continuously monitor a Windows service and detect state changes.
*/
BOOL monitorService(
    SC_HANDLE serviceHandle,
    const WCHAR *serviceName,
    DWORD pollingIntervalMs
)
{
    SERVICE_STATUS_PROCESS currentStatus = {0};
    DWORD previousState = 0;
    DWORD currentState = 0;

    /* Get the initial service status */
    if (!queryServiceStatus(serviceHandle, &currentStatus))
    {
        return FALSE;
    }

    /* Store the first successful reading */
    previousState = currentStatus.dwCurrentState;

    /* Display the initial service status */
    wprintf(
        L"Initial status: %ls : %ls\n",
        serviceName,
        getServiceStateName(previousState)
    );

    /* Continue monitoring until a query fails */
   while (InterlockedCompareExchange(
           &g_stopRequested,
           0,
           0) == 0)
{
    /* Wait before the next status query */
    Sleep(pollingIntervalMs);

    /* Stop if Ctrl+C was requested during the wait */
    if (InterlockedCompareExchange(
            &g_stopRequested,
            0,
            0) != 0)
    {
        break;
    }

    /* Retrieve the latest service status */
    if (!queryServiceStatus(serviceHandle, &currentStatus))
    {
        return FALSE;
    }

    currentState = currentStatus.dwCurrentState;

    /* Check whether the service state has changed */
    if (previousState != currentState)
    {
        logStatusChange(
            serviceName,
            previousState,
            currentState
        );
    }

    /* Save the current state for the next comparison */
    previousState = currentState;
}

/* Monitoring ended normally */
return TRUE;
}


/*
Function: consoleControlHandler
Purpose : Receive console control events and request shutdown.
*/
BOOL WINAPI consoleControlHandler(DWORD controlType)
{
    switch (controlType)
    {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:

            /* Request shutdown safely */
            InterlockedExchange(&g_stopRequested, 1);

            return TRUE;

        default:
            return FALSE;
    }
}
void cleanupResources(
    SC_HANDLE *serviceHandle,
    SC_HANDLE *scmHandle
)
{
    /* Close the service handle first */
    if (*serviceHandle != NULL)
    {
        if (CloseServiceHandle(*serviceHandle))
        {
            *serviceHandle = NULL;
        }
        else
        {
            DWORD errorCode = GetLastError();

            wprintf(L"Error closing service handle: %lu\n",
                    errorCode);
        }
    }

    /* Close the SCM handle next */
    if (*scmHandle != NULL)
    {
        if (CloseServiceHandle(*scmHandle))
        {
            *scmHandle = NULL;
        }
        else
        {
            DWORD errorCode = GetLastError();

            wprintf(L"Error closing SCM handle: %lu\n",
                    errorCode);
        }
    }
}

/*
Function: main
Purpose : Coordinate service monitoring and resource management.
*/
int main(void)
{
    WCHAR serviceName[MAX_SERVICE_NAME_LENGTH] = {0};

    DWORD pollingIntervalSeconds = 0;
    DWORD pollingIntervalMs = 0;

    SC_HANDLE scmHandle = NULL;
    SC_HANDLE serviceHandle = NULL;

    BOOL handlerRegistered = FALSE;
    BOOL monitoringResult = FALSE;

    int exitCode = 1;

    wprintf(L"\nWindows Service Status Monitor\n");
    wprintf(L"------------------------------\n");

    /* Read the requested service name */
    if (!getServiceName(serviceName, MAX_SERVICE_NAME_LENGTH))
    {
        goto cleanup;
    }

    /* Read and validate the polling interval */
    if (!getPollingInterval(&pollingIntervalSeconds))
    {
        goto cleanup;
    }

    /* Convert polling interval from seconds to milliseconds */
    pollingIntervalMs =
        pollingIntervalSeconds * MILLISECONDS_PER_SECOND;

    /* Open the Windows Service Control Manager */
    scmHandle = openServiceManager();

    if (scmHandle == NULL)
    {
        goto cleanup;
    }

    /* Open the requested Windows service */
    serviceHandle = openRequestedService(scmHandle, serviceName);

    if (serviceHandle == NULL)
    {
        goto cleanup;
    }

    /* Register the console control handler */
    if (!SetConsoleCtrlHandler(consoleControlHandler, TRUE))
    {
        DWORD errorCode = GetLastError();

        wprintf(L"Error registering console handler: %lu\n",
                errorCode);

        goto cleanup;
    }

    handlerRegistered = TRUE;

    wprintf(L"\nMonitoring service: %ls\n", serviceName);
    wprintf(L"Polling interval: %lu seconds\n",
            pollingIntervalSeconds);
    wprintf(L"Press Ctrl+C to stop monitoring.\n\n");

    /* Start continuous service monitoring */
    monitoringResult = monitorService(
        serviceHandle,
        serviceName,
        pollingIntervalMs
    );

    if (monitoringResult)
    {
        exitCode = 0;
    }

cleanup:

    /* Unregister the console handler if it was registered */
    if (handlerRegistered)
    {
        if (!SetConsoleCtrlHandler(consoleControlHandler, FALSE))
        {
            DWORD errorCode = GetLastError();

            wprintf(L"Error unregistering console handler: %lu\n",
                    errorCode);

            exitCode = 1;
        }
    }

    /* Release Windows service and SCM handles */
    cleanupResources(&serviceHandle, &scmHandle);

    wprintf(L"\nService monitor terminated.\n");

    return exitCode;
}

