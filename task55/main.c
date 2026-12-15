
/*
Build command:
cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe /link Pdh.lib
*/

#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <wchar.h>
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>

#include "config.h"

/* Define the supported counter conversion types. */
typedef enum
{
    CONVERSION_NONE,
    CONVERSION_BYTES_TO_MB
} ConversionType;

/* Store information about a supported performance counter. */
typedef struct
{
    const wchar_t *counterPath;
    const wchar_t *displayName;
    const wchar_t *displayUnit;
    ConversionType conversion;
} CounterInfo;

/* List of performance counters supported by this program. */
static const CounterInfo supportedCounters[] =
{
    {
        CPU_COUNTER_PATH,
        L"CPU Usage",
        L"%",
        CONVERSION_NONE
    },
    {
        MEMORY_COUNTER_PATH,
        L"Available Memory",
        L"MB",
        CONVERSION_BYTES_TO_MB
    },
    {
        DISK_READ_COUNTER_PATH,
        L"Disk Read Rate",
        L"Bytes/sec",
        CONVERSION_NONE
    }
};

/* Shared flag used to stop sampling when Ctrl+C is pressed. */
static volatile LONG stopRequested = 0;

/* Handle Ctrl+C from the console. */
BOOL WINAPI consoleHandler(DWORD signalType)
{
    if (signalType == CTRL_C_EVENT)
    {
        InterlockedExchange(&stopRequested, 1);
        return TRUE;
    }

    return FALSE;
}

/* Check whether the user requested the program to stop. */
BOOL isStopRequested(void)
{
    return InterlockedCompareExchange(&stopRequested, 0, 0) != 0;
}

/* Print a readable description of a PDH error. */
void printPdhError(const wchar_t *operation, PDH_STATUS status)
{
    wchar_t errorMessage[512] = { 0 };

    HMODULE pdhModule = GetModuleHandleW(L"pdh.dll");

    DWORD messageLength = 0;

    /* Try to retrieve the error description from PDH.dll. */
    if (pdhModule != NULL)
    {
        messageLength = FormatMessageW(
            FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_IGNORE_INSERTS,
            pdhModule,
            (DWORD)status,
            0,
            errorMessage,
            512,
            NULL
        );
    }

    /* Try the Windows system message table if unavailable. */
    if (messageLength == 0)
    {
        messageLength = FormatMessageW(
            FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            NULL,
            (DWORD)status,
            0,
            errorMessage,
            512,
            NULL
        );
    }

    fwprintf(stderr,
             L"[ERROR] %ls failed. Status: 0x%08lX\n",
             operation,
             (unsigned long)status);

    if (messageLength > 0)
    {
        fwprintf(stderr, L"         %ls", errorMessage);
    }
}

/* Find information for a supported performance counter. */
const CounterInfo *findCounterInfo(const wchar_t *counterPath)
{
    size_t counterCount =
        sizeof(supportedCounters) / sizeof(supportedCounters[0]);

    size_t index;

    /* Compare the selected path with each supported counter path. */
    for (index = 0; index < counterCount; index++)
    {
        if (_wcsicmp(
                counterPath,
                supportedCounters[index].counterPath) == 0)
        {
            return &supportedCounters[index];
        }
    }

    /* Return NULL when the counter is not in our supported list. */
    return NULL;
}

/* Read the performance counter path entered by the user. */
BOOL readCounterPath(wchar_t *counterPath, size_t bufferSize)
{
    wchar_t inputPath[COUNTER_PATH_MAX] = { 0 };

    wprintf(L"Enter the performance counter path:\n");
    wprintf(L"Press Enter to use the default path.\n");
    wprintf(L"Default: %ls\n> ", COUNTER_PATH);

    if (fgetws(inputPath, COUNTER_PATH_MAX, stdin) == NULL)
    {
        return FALSE;
    }

    /* Remove the newline from the input. */
    inputPath[wcscspn(inputPath, L"\r\n")] = L'\0';

    /* Use the configured default when the user enters nothing. */
    if (inputPath[0] == L'\0')
    {
        return wcscpy_s(
            counterPath,
            bufferSize,
            COUNTER_PATH
        ) == 0;
    }

    /* Copy the user's selected counter path. */
    return wcscpy_s(
        counterPath,
        bufferSize,
        inputPath
    ) == 0;
}

/* Read and validate the sampling interval. */
BOOL readSampleInterval(DWORD *interval)
{
    wchar_t input[32] = { 0 };
    wchar_t *endPointer = NULL;

    unsigned long value;

    wprintf(L"\nEnter sampling interval in milliseconds:\n");
    wprintf(L"Press Enter to use the default (%lu ms).\n",
            (unsigned long)SAMPLE_INTERVAL_MS);
    wprintf(L"> ");

    if (fgetws(input, 32, stdin) == NULL)
    {
        return FALSE;
    }

    /* Remove the newline from the input. */
    input[wcscspn(input, L"\r\n")] = L'\0';

    /* Use the configured default when the user enters nothing. */
    if (input[0] == L'\0')
    {
        *interval = SAMPLE_INTERVAL_MS;
    }
    else
    {
        errno = 0;

        value = wcstoul(input, &endPointer, 10);

        /* Reject invalid characters and out-of-range values. */
        if (endPointer == input ||
            *endPointer != L'\0' ||
            input[0] == L'-' ||
            errno == ERANGE ||
            value == 0 ||
            value > MAXDWORD)
        {
            fwprintf(stderr, L"[ERROR] Invalid sampling interval.\n");
            return FALSE;
        }

        *interval = (DWORD)value;
    }

    /* Validate the minimum sampling interval. */
    if (*interval < MIN_SAMPLE_INTERVAL_MS)
    {
        fwprintf(stderr,
                 L"[ERROR] Sampling interval must be at least %lu ms.\n",
                 (unsigned long)MIN_SAMPLE_INTERVAL_MS);

        return FALSE;
    }

    return TRUE;
}

/* Open a PDH query. */
PDH_STATUS openPerformanceQuery(PDH_HQUERY *queryHandle)
{
    return PdhOpenQueryW(
        NULL,           /* Use real-time performance data. */
        0,              /* No user-defined data. */
        queryHandle     /* Receive the query handle. */
    );
}

/* Add the selected performance counter to the query. */
PDH_STATUS addPerformanceCounter(
    PDH_HQUERY queryHandle,
    const wchar_t *counterPath,
    PDH_HCOUNTER *counterHandle)
{
    return PdhAddEnglishCounterW(
        queryHandle,    /* Existing query handle. */
        counterPath,    /* Counter path selected by the user. */
        0,              /* No user-defined data. */
        counterHandle   /* Receive the counter handle. */
    );
}

/* Collect the initial sample to establish the baseline. */
PDH_STATUS collectInitialSample(PDH_HQUERY queryHandle)
{
    return PdhCollectQueryData(queryHandle);
}

/* Apply the conversion rule for a supported counter. */
double convertCounterValue(
    double rawValue,
    const CounterInfo *counterInfo)
{
    /* Unknown counters are returned without conversion. */
    if (counterInfo == NULL)
    {
        return rawValue;
    }

    switch (counterInfo->conversion)
    {
        case CONVERSION_BYTES_TO_MB:
            return rawValue / BYTES_PER_MB;

        case CONVERSION_NONE:
        default:
            return rawValue;
    }
}

/* Collect, format, validate, convert, and display one reading. */
PDH_STATUS sampleCounter(
    PDH_HQUERY queryHandle,
    PDH_HCOUNTER counterHandle,
    const CounterInfo *counterInfo)
{
    PDH_STATUS status;

    PDH_FMT_COUNTERVALUE counterValue = { 0 };

    SYSTEMTIME currentTime;

    double displayValue;

    /* Collect the next performance sample. */
    status = PdhCollectQueryData(queryHandle);

    if (status != ERROR_SUCCESS)
    {
        printPdhError(L"PdhCollectQueryData", status);
        return status;
    }

    /* Convert raw counter data into a formatted numeric value. */
    status = PdhGetFormattedCounterValue(
        counterHandle,      /* Counter to format. */
        COUNTER_FORMAT,     /* Numeric format from config.h. */
        NULL,               /* No counter type output required. */
        &counterValue       /* Receive the formatted value. */
    );

    if (status != ERROR_SUCCESS)
    {
        printPdhError(L"PdhGetFormattedCounterValue", status);
        return status;
    }

    /* Accept only valid or newly updated counter data. */
    if (counterValue.CStatus != PDH_CSTATUS_VALID_DATA &&
        counterValue.CStatus != PDH_CSTATUS_NEW_DATA)
    {
        fwprintf(stderr,
                 L"[WARNING] Counter data is unavailable. "
                 L"Counter status: 0x%08lX\n",
                 (unsigned long)counterValue.CStatus);

        return PDH_INVALID_DATA;
    }

    /* Apply the conversion rule for the selected counter. */
    displayValue = convertCounterValue(
        counterValue.doubleValue,
        counterInfo
    );

    /* Get the current local time. */
    GetLocalTime(&currentTime);

    /* Display known counter values with their correct units. */
    if (counterInfo != NULL)
    {
        wprintf(L"[%02u:%02u:%02u] %ls = %.2f %ls\n",
                currentTime.wHour,
                currentTime.wMinute,
                currentTime.wSecond,
                counterInfo->displayName,
                displayValue,
                counterInfo->displayUnit);
    }
    else
    {
        /* Unknown counters display their raw numeric value. */
        wprintf(L"[%02u:%02u:%02u] Raw value = %.2f\n",
                currentTime.wHour,
                currentTime.wMinute,
                currentTime.wSecond,
                displayValue);
    }

    return ERROR_SUCCESS;
}

/* Run the continuous performance counter sampling loop. */
PDH_STATUS runSamplingLoop(
    PDH_HQUERY queryHandle,
    PDH_HCOUNTER counterHandle,
    DWORD interval,
    const CounterInfo *counterInfo)
{
    PDH_STATUS status;

    while (!isStopRequested())
    {
        /* Wait for the selected sampling interval. */
        Sleep(interval);

        /* Do not collect another sample after Ctrl+C. */
        if (isStopRequested())
        {
            break;
        }

        /* Collect and display the next reading. */
        status = sampleCounter(
            queryHandle,
            counterHandle,
            counterInfo
        );

        if (status != ERROR_SUCCESS)
        {
            fwprintf(stderr, L"[ERROR] Sampling stopped.\n");
            return status;
        }
    }

    return ERROR_SUCCESS;
}

/* Program entry point. */
int main(void)
{
    PDH_STATUS status;

    PDH_HQUERY queryHandle = NULL;
    PDH_HCOUNTER counterHandle = NULL;

    wchar_t counterPath[COUNTER_PATH_MAX] = { 0 };

    DWORD sampleInterval = 0;

    const CounterInfo *counterInfo = NULL;

    int exitCode = 1;

    /* Register the Ctrl+C handler. */
    if (!SetConsoleCtrlHandler(consoleHandler, TRUE))
    {
        fwprintf(stderr,
                 L"[ERROR] Could not register Ctrl+C handler. "
                 L"Windows error: %lu\n",
                 GetLastError());

        return 1;
    }

    wprintf(L"\n========================================\n");
    wprintf(L"       PERFORMANCE COUNTER SAMPLER\n");
    wprintf(L"========================================\n\n");

    /* Step 1: Get the counter path from the user. */
    if (!readCounterPath(
            counterPath,
            sizeof(counterPath) / sizeof(counterPath[0])))
    {
        fwprintf(stderr, L"[ERROR] Could not read counter path.\n");
        goto cleanup;
    }

    /* Step 2: Identify the selected counter if it is supported. */
    counterInfo = findCounterInfo(counterPath);

    /* Step 3: Get the sampling interval from the user. */
    if (!readSampleInterval(&sampleInterval))
    {
        goto cleanup;
    }

    /* Display the user's monitoring request. */
    wprintf(L"\n========================================\n");
    wprintf(L"        USER MONITORING REQUEST\n");
    wprintf(L"========================================\n");

    wprintf(L"Requested counter : %ls\n", counterPath);

    if (counterInfo != NULL)
    {
        wprintf(L"Counter type      : %ls\n",
                counterInfo->displayName);

        wprintf(L"Display unit      : %ls\n",
                counterInfo->displayUnit);
    }
    else
    {
        wprintf(L"Counter type      : Unknown\n");
        wprintf(L"Display format    : Raw numeric value\n");
    }

    wprintf(L"Sampling interval : %lu ms\n",
            (unsigned long)sampleInterval);

    wprintf(L"Monitoring status : STARTING\n");
    wprintf(L"========================================\n\n");

    /* Step 4: Open the PDH query. */
    status = openPerformanceQuery(&queryHandle);

    if (status != ERROR_SUCCESS)
    {
        printPdhError(L"PdhOpenQueryW", status);
        goto cleanup;
    }

    wprintf(L"[INFO] Performance query opened successfully.\n");

    /* Step 5: Add the selected performance counter. */
    status = addPerformanceCounter(
        queryHandle,
        counterPath,
        &counterHandle
    );

    if (status != ERROR_SUCCESS)
    {
        printPdhError(L"PdhAddEnglishCounterW", status);
        goto cleanup;
    }

    wprintf(L"[INFO] Performance counter added successfully.\n");

    /* Step 6: Collect the initial baseline sample. */
    status = collectInitialSample(queryHandle);

    if (status != ERROR_SUCCESS)
    {
        printPdhError(L"Initial PdhCollectQueryData", status);
        goto cleanup;
    }

    wprintf(L"[INFO] Initial sample collected successfully.\n");
    wprintf(L"[INFO] Monitoring is now RUNNING.\n");
    wprintf(L"[INFO] Press Ctrl+C to stop monitoring.\n\n");

    /* Step 7: Continuously collect and display readings. */
    status = runSamplingLoop(
        queryHandle,
        counterHandle,
        sampleInterval,
        counterInfo
    );

    if (status == ERROR_SUCCESS)
    {
        exitCode = 0;
    }

    if (isStopRequested())
    {
        wprintf(L"\n[INFO] Ctrl+C received. Monitoring stopped.\n");
    }

cleanup:

    /* Step 8: Close the query and its associated counter handles. */
    if (queryHandle != NULL)
    {
        status = PdhCloseQuery(queryHandle);

        if (status != ERROR_SUCCESS)
        {
            printPdhError(L"PdhCloseQuery", status);
            exitCode = 1;
        }
        else
        {
            wprintf(L"[INFO] Query closed successfully.\n");
        }
    }

    /* Unregister the Ctrl+C handler. */
    if (!SetConsoleCtrlHandler(consoleHandler, FALSE))
    {
        fwprintf(stderr,
                 L"[WARNING] Could not unregister Ctrl+C handler. "
                 L"Windows error: %lu\n",
                 GetLastError());
    }

    wprintf(L"[INFO] Program exited.\n");

    return exitCode;
}
