
/*
    File: reader.c

    Build command:
        cl /nologo /W4 /TC reader.c /Fe:reader.exe

    Purpose:
        Opens shared memory created by writer.exe
        and displays the latest telemetry.

    Reader can start before the writer.
*/

#include <windows.h>
#include <stdio.h>

#include "telemetry.h"


/* -------------------------------------------------
   1. Configuration and global variables
   ------------------------------------------------- */

#define MAX_RETRIES 40
#define RETRY_INTERVAL_MS 500
#define MAX_READS 60

static HANDLE g_hMapping = NULL;
static HANDLE g_hMutex = NULL;

static const TelemetryData* g_sharedData = NULL;


/* -------------------------------------------------
   2. Error handling
   ------------------------------------------------- */

static void PrintWindowsError(const char* message)
{
    DWORD errorCode = GetLastError();

    printf("%s. Windows error code: %lu\n",
           message,
           errorCode);
}


/* -------------------------------------------------
   3. Open shared memory
   ------------------------------------------------- */

static BOOL OpenSharedMemory(void)
{
    int attempt;

    for (attempt = 1; attempt <= MAX_RETRIES; attempt++)
    {
        g_hMapping = OpenFileMappingW(
            FILE_MAP_READ,          // Request read-only access
            FALSE,                  // Do not inherit this handle
            SHARED_MEMORY_NAME      // Mapping name created by writer
        );

        if (g_hMapping != NULL)
        {
            printf("Connected to shared memory.\n");
            return TRUE;
        }

        // The writer may not have started yet.
        if (GetLastError() != ERROR_FILE_NOT_FOUND)
        {
            PrintWindowsError("OpenFileMappingW failed");
            return FALSE;
        }

        printf("Waiting for writer... attempt %d/%d\n",
               attempt, MAX_RETRIES);

        Sleep(RETRY_INTERVAL_MS);   // Wait before trying again
    }

    printf("Writer did not create shared memory in time.\n");

    return FALSE;
}


/* -------------------------------------------------
   4. Map shared memory
   ------------------------------------------------- */

static BOOL MapSharedMemory(void)
{
    g_sharedData = (const TelemetryData*)MapViewOfFile(
        g_hMapping,                 // Mapping handle opened earlier
        FILE_MAP_READ,              // Map with read-only access
        0,                          // High 32 bits of starting offset
        0,                          // Low 32 bits of starting offset
        sizeof(TelemetryData)       // Number of bytes to map
    );

    if (g_sharedData == NULL)
    {
        PrintWindowsError("MapViewOfFile failed");
        return FALSE;
    }

    printf("Shared memory mapped successfully.\n");

    return TRUE;
}


/* -------------------------------------------------
   5. Open the named mutex
   ------------------------------------------------- */

static BOOL OpenTelemetryMutex(void)
{
    int attempt;

    for (attempt = 1; attempt <= MAX_RETRIES; attempt++)
    {
        g_hMutex = OpenMutexW(
            SYNCHRONIZE | MUTEX_MODIFY_STATE, // Wait and release rights
            FALSE,                            // Do not inherit handle
            MUTEX_NAME                        // Mutex name created by writer
        );

        if (g_hMutex != NULL)
        {
            printf("Connected to named mutex.\n");
            return TRUE;
        }

        // The writer may have created the mapping but not the mutex yet.
        if (GetLastError() != ERROR_FILE_NOT_FOUND)
        {
            PrintWindowsError("OpenMutexW failed");
            return FALSE;
        }

        printf("Waiting for writer mutex... attempt %d/%d\n",
               attempt, MAX_RETRIES);

        Sleep(RETRY_INTERVAL_MS);   // Wait before trying again
    }

    printf("Writer mutex was not found in time.\n");

    return FALSE;
}


/* -------------------------------------------------
   6. Validate and display telemetry
   ------------------------------------------------- */

static BOOL ReadTelemetry(void)
{
    DWORD waitResult;
    BOOL dataValid = FALSE;
    uint32_t sequence = 0;
    int32_t temperatureCenti = 0;

    waitResult = WaitForSingleObject(
        g_hMutex,       // Mutex that protects shared telemetry
        INFINITE        // Wait until the mutex is available
    );

    if (waitResult == WAIT_FAILED)
    {
        PrintWindowsError("WaitForSingleObject failed");
        return FALSE;
    }

    if (waitResult == WAIT_ABANDONED)
    {
        printf("\nWARNING: Previous mutex owner terminated.\n");
        printf("Checking shared data carefully.\n");
    }
    else if (waitResult != WAIT_OBJECT_0)
    {
        printf("Unexpected mutex wait result: %lu\n", waitResult);
        return FALSE;
    }

    /*
       Both WAIT_OBJECT_0 and WAIT_ABANDONED mean
       that this thread now owns the mutex.
    */

    // Check whether the structure version is supported.
    if (g_sharedData->version != TELEMETRY_VERSION)
    {
        printf("Unsupported telemetry structure version: %lu\n",
               (unsigned long)g_sharedData->version);
    }
    else if (g_sharedData->isValid != 1)
    {
        printf("Telemetry data is invalid or incomplete.\n");
    }
    else if (g_sharedData->temperatureCenti < -10000 ||
             g_sharedData->temperatureCenti > 10000)
    {
        printf("Temperature value is outside the accepted range.\n");
    }
    else
    {
        // Copy values while holding the mutex.
        sequence = g_sharedData->sequence;
        temperatureCenti = g_sharedData->temperatureCenti;

        dataValid = TRUE;
    }

    // Release the mutex after reading.
    if (!ReleaseMutex(g_hMutex))
    {
        PrintWindowsError("ReleaseMutex failed");
        return FALSE;
    }

    if (dataValid)
    {
        printf("\nTelemetry:\n");
        printf("Sequence: %lu\n", (unsigned long)sequence);
        printf("Temperature: %.2f C\n",
               temperatureCenti / 100.0);
    }

    return TRUE;
}


/* -------------------------------------------------
   7. Cleanup resources
   ------------------------------------------------- */

static void Cleanup(void)
{
    printf("\nCleaning up reader resources...\n");

    if (g_sharedData != NULL)
    {
        if (!UnmapViewOfFile(g_sharedData)) // Release mapped view
        {
            PrintWindowsError("UnmapViewOfFile failed");
        }

        g_sharedData = NULL;
    }

    if (g_hMutex != NULL)
    {
        if (!CloseHandle(g_hMutex))         // Close mutex handle
        {
            PrintWindowsError("Closing mutex failed");
        }

        g_hMutex = NULL;
    }

    if (g_hMapping != NULL)
    {
        if (!CloseHandle(g_hMapping))       // Close mapping handle
        {
            PrintWindowsError("Closing mapping failed");
        }

        g_hMapping = NULL;
    }

    printf("Reader cleanup completed.\n");
}


/* -------------------------------------------------
   8. Main function
   ------------------------------------------------- */

int main(void)
{
    int count;

    printf("Shared Memory Telemetry Reader\n");
    printf("--------------------------------\n");

    // Step 1: Open the writer's shared memory.
    if (!OpenSharedMemory())
    {
        goto cleanup;
    }

    // Step 2: Map the shared memory into this process.
    if (!MapSharedMemory())
    {
        goto cleanup;
    }

    // Step 3: Open the writer's named mutex.
    if (!OpenTelemetryMutex())
    {
        goto cleanup;
    }

    // Step 4: Read telemetry repeatedly.
    for (count = 0; count < MAX_READS; count++)
    {
        if (!ReadTelemetry())
        {
            goto cleanup;
        }

        Sleep(READER_INTERVAL_MS);  // Wait before the next read
    }

    printf("\nReader completed all reads.\n");


cleanup:

    // Release all resources before exiting.
    Cleanup();

    return 0;
}
