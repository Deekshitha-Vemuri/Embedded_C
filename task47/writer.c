
/*
    File: writer.c

    Build command:
        cl /nologo /W4 /TC writer.c /Fe:writer.exe

    Purpose:
        Creates shared memory and writes simulated
        temperature telemetry every second.

    Only one writer process is supported.
*/

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "telemetry.h"


/* -------------------------------------------------
   1. Global variables
   ------------------------------------------------- */

static HANDLE g_hMapping = NULL;       // Shared memory handle
static HANDLE g_hMutex = NULL;         // Mutex handle
static TelemetryData* g_sharedData = NULL; // Shared memory pointer

#define MAX_UPDATES 30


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
   3. Create shared memory
   ------------------------------------------------- */

static BOOL CreateSharedMemory(void)
{
    DWORD errorCode;

    g_hMapping = CreateFileMappingW(
        INVALID_HANDLE_VALUE,           // Use page-file-backed memory
        NULL,                            // Use default security attributes
        PAGE_READWRITE,                  // Allow reading and writing
        0,                               // High 32 bits of mapping size
        (DWORD)sizeof(TelemetryData),    // Low 32 bits of mapping size
        SHARED_MEMORY_NAME               // Name shared with the reader
    );

    if (g_hMapping == NULL)
    {
        PrintWindowsError("CreateFileMappingW failed");
        return FALSE;
    }

    // Check whether another process already created this mapping.
    errorCode = GetLastError();

    if (errorCode == ERROR_ALREADY_EXISTS)
    {
        printf("Shared memory already exists.\n");
        printf("Another writer may already be running.\n");
        return FALSE;
    }

    printf("Shared memory created successfully.\n");

    return TRUE;
}


/* -------------------------------------------------
   4. Map shared memory into this process
   ------------------------------------------------- */

static BOOL MapSharedMemory(void)
{
    g_sharedData = (TelemetryData*)MapViewOfFile(
        g_hMapping,                 // Handle of the mapping object
        FILE_MAP_WRITE,             // Allow writing to shared memory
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
   5. Create the named mutex
   ------------------------------------------------- */

static BOOL CreateTelemetryMutex(void)
{
    DWORD errorCode;

    g_hMutex = CreateMutexW(
        NULL,           // Use default security attributes
        FALSE,          // Do not take ownership immediately
        MUTEX_NAME      // Mutex name shared with the reader
    );

    if (g_hMutex == NULL)
    {
        PrintWindowsError("CreateMutexW failed");
        return FALSE;
    }

    errorCode = GetLastError();

    if (errorCode == ERROR_ALREADY_EXISTS)
    {
        printf("Mutex already exists.\n");
        printf("Cannot start another writer.\n");
        return FALSE;
    }

    printf("Named mutex created successfully.\n");

    return TRUE;
}


/* -------------------------------------------------
   6. Initialize shared telemetry data
   ------------------------------------------------- */

static BOOL InitializeTelemetry(void)
{
    DWORD waitResult;

    waitResult = WaitForSingleObject(
        g_hMutex,       // Mutex to acquire
        INFINITE        // Wait until the mutex is available
    );

    if (waitResult != WAIT_OBJECT_0)
    {
        printf("Could not acquire mutex for initialization.\n");

        if (waitResult == WAIT_FAILED)
        {
            PrintWindowsError("WaitForSingleObject failed");
        }

        return FALSE;
    }

    // Initialize the shared structure while holding the mutex.
    g_sharedData->isValid = 0;

    g_sharedData->version = TELEMETRY_VERSION;
    g_sharedData->sequence = 0;
    g_sharedData->temperatureCenti = 0;

    g_sharedData->isValid = 1;

    if (!ReleaseMutex(g_hMutex))     // Release the mutex we acquired
    {
        PrintWindowsError("ReleaseMutex failed");
        return FALSE;
    }

    printf("Telemetry initialized successfully.\n");

    return TRUE;
}


/* -------------------------------------------------
   7. Generate and update telemetry
   ------------------------------------------------- */

static BOOL UpdateTelemetry(void)
{
    DWORD waitResult;
    int temperature;

    // Generate a temperature between 20.00 and 30.00 C.
    temperature = 2000 + (rand() % 1001);

    waitResult = WaitForSingleObject(
        g_hMutex,       // Mutex to acquire before writing
        INFINITE        // Wait until the mutex is available
    );

    if (waitResult != WAIT_OBJECT_0)
    {
        printf("Could not acquire mutex for updating.\n");

        if (waitResult == WAIT_FAILED)
        {
            PrintWindowsError("WaitForSingleObject failed");
        }

        return FALSE;
    }

    // Mark the data invalid while updating it.
    g_sharedData->isValid = 0;

    // Update the telemetry fields.
    g_sharedData->sequence++;
    g_sharedData->temperatureCenti = temperature;

    // Mark the complete data as valid.
    g_sharedData->isValid = 1;

    printf(
        "Updated: seq=%lu temp=%.2f C\n",
        (unsigned long)g_sharedData->sequence,
        g_sharedData->temperatureCenti / 100.0
    );

    if (!ReleaseMutex(g_hMutex))     // Release the mutex after updating
    {
        PrintWindowsError("ReleaseMutex failed");
        return FALSE;
    }

    return TRUE;
}


/* -------------------------------------------------
   8. Cleanup resources
   ------------------------------------------------- */

static void Cleanup(void)
{
    printf("\nCleaning up writer resources...\n");

    if (g_sharedData != NULL)
    {
        if (!UnmapViewOfFile(g_sharedData))  // Release the mapped view
        {
            PrintWindowsError("UnmapViewOfFile failed");
        }

        g_sharedData = NULL;
    }

    if (g_hMutex != NULL)
    {
        if (!CloseHandle(g_hMutex))          // Close the mutex handle
        {
            PrintWindowsError("Closing mutex failed");
        }

        g_hMutex = NULL;
    }

    if (g_hMapping != NULL)
    {
        if (!CloseHandle(g_hMapping))        // Close the mapping handle
        {
            PrintWindowsError("Closing mapping failed");
        }

        g_hMapping = NULL;
    }

    printf("Writer cleanup completed.\n");
}


/* -------------------------------------------------
   9. Main function
   ------------------------------------------------- */

int main(void)
{
    int count;

    printf("Shared Memory Telemetry Writer\n");
    printf("--------------------------------\n");

    // Initialize random number generation.
    srand((unsigned int)time(NULL));

    // Step 1: Create the shared memory mapping.
    if (!CreateSharedMemory())
    {
        goto cleanup;
    }

    // Step 2: Map the shared memory.
    if (!MapSharedMemory())
    {
        goto cleanup;
    }

    // Step 3: Create the named mutex.
    if (!CreateTelemetryMutex())
    {
        goto cleanup;
    }

    // Step 4: Initialize the shared structure.
    if (!InitializeTelemetry())
    {
        goto cleanup;
    }

    // Step 5: Generate and write telemetry repeatedly.
    for (count = 0; count < MAX_UPDATES; count++)
    {
        if (!UpdateTelemetry())
        {
            goto cleanup;
        }

        Sleep(UPDATE_INTERVAL_MS);    // Wait one second before next update
    }

    printf("\nWriter completed all updates.\n");


cleanup:

    // Release all resources before exiting.
    Cleanup();

    return 0;
}
