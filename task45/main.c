
/*
    Task 45: Directory Change Watcher

    Description:
    Monitors a directory and reports file and directory changes.

    Features:
    1. Detect created, modified and deleted entries.
    2. Detect rename operations.
    3. Monitor for a user-specified duration.
    4. Parse multiple notifications from one buffer.
    5. Handle notification buffer overflow.
    6. Cancel pending asynchronous operations safely.

    MSVC Build Command:
    cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe /link kernel32.lib
*/

#include <windows.h>  // Windows filesystem and synchronization APIs
#include <stdio.h>    // Console input and output
#include <wchar.h>    // Wide-character string functions
#include <stdlib.h>   // wcstoul()
#include <errno.h>    // errno and ERANGE


// ----------------------------------------------------
// 1. Constants
// ----------------------------------------------------

#define BUFFER_SIZE 16384
#define PATH_CAPACITY 1024
#define MAX_WATCH_SECONDS 86400


// ----------------------------------------------------
// 2. Function declarations
// ----------------------------------------------------

BOOL ProcessNotifications(
    BYTE *buffer,
    DWORD bytesReturned,
    wchar_t *oldFileName,
    size_t oldNameCapacity
);

void CancelPendingOperation(
    HANDLE hDirectory,
    HANDLE hEvent,
    OVERLAPPED *overlapped
);


// ----------------------------------------------------
// 3. Process notification records
// ----------------------------------------------------

BOOL ProcessNotifications(
    BYTE *buffer,
    DWORD bytesReturned,
    wchar_t *oldFileName,
    size_t oldNameCapacity
)
{
    DWORD offset = 0;

    // Fixed fields before the variable-length filename.
    const DWORD headerSize =
        FIELD_OFFSET(FILE_NOTIFY_INFORMATION, FileName);

    // Start with the first notification record.
    while (offset < bytesReturned)
    {
        DWORD remaining = bytesReturned - offset;

        // Make sure the fixed structure fields are available.
        if (remaining < headerSize)
        {
            wprintf(L"\nError: Incomplete notification record.\n");
            return FALSE;
        }

        FILE_NOTIFY_INFORMATION *entry =
            (FILE_NOTIFY_INFORMATION *)(buffer + offset);

        DWORD nameBytes = entry->FileNameLength;

        // Filename length must contain complete WCHAR elements.
        if (nameBytes % sizeof(WCHAR) != 0)
        {
            wprintf(L"\nError: Invalid filename length.\n");
            return FALSE;
        }

        // Make sure the complete filename is inside the buffer.
        if (nameBytes > remaining - headerSize)
        {
            wprintf(L"\nError: Filename exceeds notification buffer.\n");
            return FALSE;
        }

        size_t nameLength = nameBytes / sizeof(WCHAR);

        // Leave one position for the null terminator.
        if (nameLength >= oldNameCapacity)
        {
            wprintf(L"\nError: Filename is too long to process.\n");
            return FALSE;
        }

        // Copy the filename into our own null-terminated buffer.
        wchar_t fileName[BUFFER_SIZE / sizeof(WCHAR)];

        wmemcpy(fileName, entry->FileName, nameLength);
        fileName[nameLength] = L'\0';


        // --------------------------------------------
        // Identify the filesystem operation
        // --------------------------------------------

        switch (entry->Action)
        {
            case FILE_ACTION_ADDED:

                wprintf(L"[CREATED] %ls\n", fileName);
                break;


            case FILE_ACTION_REMOVED:

                wprintf(L"[DELETED] %ls\n", fileName);
                break;


            case FILE_ACTION_MODIFIED:

                wprintf(L"[MODIFIED] %ls\n", fileName);
                break;


            case FILE_ACTION_RENAMED_OLD_NAME:

                // An earlier old-name notification may not have
                // received its matching new-name notification.
                if (oldFileName[0] != L'\0')
                {
                    wprintf(
                        L"[RENAMED - UNMATCHED OLD NAME] %ls\n",
                        oldFileName
                    );
                }

                // Save the old filename for the matching new name.
                wmemcpy(oldFileName, fileName, nameLength + 1);

                break;


            case FILE_ACTION_RENAMED_NEW_NAME:

                if (oldFileName[0] != L'\0')
                {
                    wprintf(
                        L"[RENAMED] %ls -> %ls\n",
                        oldFileName,
                        fileName
                    );

                    // The rename pair has been processed.
                    oldFileName[0] = L'\0';
                }
                else
                {
                    // A new name arrived without a saved old name.
                    wprintf(
                        L"[RENAMED - NEW NAME ONLY] %ls\n",
                        fileName
                    );
                }

                break;


            default:

                wprintf(L"[UNKNOWN ACTION] %ls\n", fileName);
                break;
        }


        // --------------------------------------------
        // Move to the next notification record
        // --------------------------------------------

        DWORD nextOffset = entry->NextEntryOffset;

        // Zero means this is the last notification.
        if (nextOffset == 0)
        {
            break;
        }

        // The next record must not overlap the current record.
        if (nextOffset < headerSize + nameBytes ||
            nextOffset > remaining)
        {
            wprintf(L"\nError: Invalid next notification offset.\n");
            return FALSE;
        }

        // Move forward by the specified number of bytes.
        offset += nextOffset;
    }

    return TRUE;
}


// ----------------------------------------------------
// 4. Cancel and finish a pending asynchronous request
// ----------------------------------------------------

void CancelPendingOperation(
    HANDLE hDirectory,
    HANDLE hEvent,
    OVERLAPPED *overlapped
)
{
    // Request cancellation of this specific pending operation.
    if (!CancelIoEx(
            hDirectory,       // Directory handle containing the I/O request
            overlapped         // Address of the operation to cancel
        ))
    {
        DWORD errorCode = GetLastError();

        // ERROR_NOT_FOUND means the operation may have
        // completed before the cancellation request.
        if (errorCode != ERROR_NOT_FOUND)
        {
            wprintf(
                L"Warning: CancelIoEx failed. Error: %lu\n",
                (unsigned long)errorCode
            );
        }
    }

    // Wait until the operation has actually completed.
    // Do not release the buffer or OVERLAPPED structure before this.
    DWORD waitResult = WaitForSingleObject(
        hEvent,       // Event associated with the pending operation
        INFINITE      // Wait until the operation completes
    );

    if (waitResult == WAIT_OBJECT_0)
    {
        DWORD transferred = 0;

        // Retrieve the final operation result.
        // Cancellation normally completes with ERROR_OPERATION_ABORTED.
        if (!GetOverlappedResult(
                hDirectory,       // Directory handle
                overlapped,       // Operation being checked
                &transferred,    // Address receiving transferred byte count
                FALSE             // Operation has already completed
            ))
        {
            DWORD errorCode = GetLastError();

            if (errorCode != ERROR_OPERATION_ABORTED)
            {
                wprintf(
                    L"Warning: Pending operation ended with error: %lu\n",
                    (unsigned long)errorCode
                );
            }
        }
    }
    else
    {
        wprintf(L"Warning: Unable to wait for operation completion.\n");
    }
}


// ----------------------------------------------------
// 5. Main function
// ----------------------------------------------------

int main(void)
{
    // --------------------------------------------
    // Declare variables
    // --------------------------------------------

    wchar_t directoryPath[PATH_CAPACITY] = { L'\0' };
    wchar_t inputLine[64] = { L'\0' };

    wchar_t oldFileName[BUFFER_SIZE / sizeof(WCHAR)] = { L'\0' };

    DWORD durationSeconds = 0;

    HANDLE hDirectory = INVALID_HANDLE_VALUE;
    HANDLE hEvent = NULL;

    OVERLAPPED overlapped = { 0 };

    // DWORD array ensures that the notification buffer
    // has the required DWORD alignment.
    DWORD notificationBuffer[BUFFER_SIZE / sizeof(DWORD)];

    BYTE *buffer = (BYTE *)notificationBuffer;

    DWORD bytesReturned = 0;

    DWORD notifyFilter =
        FILE_NOTIFY_CHANGE_FILE_NAME |
        FILE_NOTIFY_CHANGE_DIR_NAME |
        FILE_NOTIFY_CHANGE_SIZE |
        FILE_NOTIFY_CHANGE_LAST_WRITE;

    ULONGLONG startTime = 0;
    ULONGLONG durationMilliseconds = 0;

    int result = 1;

    BOOL requestPending = FALSE;


    // --------------------------------------------
    // 6. Get directory path
    // --------------------------------------------

    wprintf(L"Directory Change Watcher\n\n");

    wprintf(L"Enter directory path: ");

    if (fgetws(directoryPath, PATH_CAPACITY, stdin) == NULL)
    {
        wprintf(L"Error: Unable to read directory path.\n");
        goto cleanup;
    }

    // Remove the newline character from the entered path.
    directoryPath[wcscspn(directoryPath, L"\r\n")] = L'\0';

    if (directoryPath[0] == L'\0')
    {
        wprintf(L"Error: Directory path cannot be empty.\n");
        goto cleanup;
    }


    // --------------------------------------------
    // 7. Get watching duration
    // --------------------------------------------

    wprintf(L"Enter watching duration (seconds): ");

    if (fgetws(inputLine, 64, stdin) == NULL)
    {
        wprintf(L"Error: Unable to read duration.\n");
        goto cleanup;
    }

    wchar_t *endPointer = NULL;

    errno = 0;

    unsigned long durationValue =
        wcstoul(inputLine, &endPointer, 10);

    // Reject invalid input and values outside our allowed range.
    while (endPointer != NULL &&
           (*endPointer == L' ' || *endPointer == L'\t' ||
            *endPointer == L'\r' || *endPointer == L'\n'))
    {
        endPointer++;
    }

    if (errno == ERANGE ||
        endPointer == inputLine ||
        *endPointer != L'\0' ||
        durationValue == 0 ||
        durationValue > MAX_WATCH_SECONDS)
    {
        wprintf(
            L"Error: Enter a duration between 1 and %d seconds.\n",
            MAX_WATCH_SECONDS
        );

        goto cleanup;
    }

    durationSeconds = (DWORD)durationValue;

    durationMilliseconds =
        (ULONGLONG)durationSeconds * 1000ULL;


    // --------------------------------------------
    // 8. Open the directory
    // --------------------------------------------

    hDirectory = CreateFileW(
        directoryPath,        // Wide-character path of the directory
        FILE_LIST_DIRECTORY,  // Permission to list directory contents
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              // Allow other applications to access the directory
        NULL,                 // Use default security settings
        OPEN_EXISTING,        // Open an existing directory
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
                              // Allow directory opening and asynchronous I/O
        NULL                  // No template file
    );

    if (hDirectory == INVALID_HANDLE_VALUE)
    {
        DWORD errorCode = GetLastError();

        wprintf(
            L"\nError: Unable to open directory. Error: %lu\n",
            (unsigned long)errorCode
        );

        goto cleanup;
    }


    // --------------------------------------------
    // 9. Create an event for asynchronous completion
    // --------------------------------------------

    hEvent = CreateEventW(
        NULL,       // Default security attributes
        TRUE,       // Manual-reset event
        FALSE,      // Initially not signaled
        NULL        // Unnamed event
    );

    if (hEvent == NULL)
    {
        DWORD errorCode = GetLastError();

        wprintf(
            L"\nError: Unable to create event. Error: %lu\n",
            (unsigned long)errorCode
        );

        goto cleanup;
    }

    // Associate the event with our OVERLAPPED structure.
    overlapped.hEvent = hEvent;


    // --------------------------------------------
    // 10. Start directory monitoring
    // --------------------------------------------

    startTime = GetTickCount64();

    wprintf(L"\nWatching directory: %ls\n", directoryPath);
    wprintf(L"Watching duration: %lu seconds\n", durationSeconds);
    wprintf(L"Press Ctrl+C to stop early.\n\n");


    // --------------------------------------------
    // 11. Main monitoring loop
    // --------------------------------------------

    while (1)
    {
        ULONGLONG currentTime = GetTickCount64();

        ULONGLONG elapsedTime = currentTime - startTime;

        // Stop when the requested duration has expired.
        if (elapsedTime >= durationMilliseconds)
        {
            break;
        }

        ULONGLONG remainingTime =
            durationMilliseconds - elapsedTime;

        // WaitForSingleObject uses a DWORD timeout.
        // Cap the value to avoid the INFINITE value.
        DWORD waitMilliseconds =
            remainingTime >= (ULONGLONG)INFINITE
                ? INFINITE - 1
                : (DWORD)remainingTime;


        // ----------------------------------------
        // Prepare a new asynchronous request
        // ----------------------------------------

        ResetEvent(hEvent);  // Reset the event before reusing it

        ZeroMemory(&overlapped, sizeof(overlapped));

        overlapped.hEvent = hEvent;

        bytesReturned = 0;


        // ----------------------------------------
        // Request directory change notifications
        // ----------------------------------------

        BOOL readStarted = ReadDirectoryChangesW(
            hDirectory,          // Directory handle to monitor
            buffer,              // Buffer receiving notification records
            sizeof(notificationBuffer),
                                 // Available buffer size in bytes
            FALSE,               // Do not monitor subdirectories
            notifyFilter,        // Types of changes to report
            NULL,                // Not used for asynchronous operation
            &overlapped,         // Tracks this asynchronous operation
            NULL                 // No completion callback
        );

        if (!readStarted)
        {
            DWORD errorCode = GetLastError();

            if (errorCode != ERROR_IO_PENDING)
            {
                wprintf(
                    L"\nError: ReadDirectoryChangesW failed. Error: %lu\n",
                    (unsigned long)errorCode
                );

                goto cleanup;
            }
        }

        requestPending = TRUE;


        // ----------------------------------------
        // Wait for notification or timeout
        // ----------------------------------------

        DWORD waitResult = WaitForSingleObject(
            hEvent,               // Event signaled when the operation completes
            waitMilliseconds     // Remaining monitoring time in milliseconds
        );

        if (waitResult == WAIT_TIMEOUT)
        {
            wprintf(L"\nWatching duration expired.\n");
            break;
        }

        if (waitResult == WAIT_FAILED)
        {
            DWORD errorCode = GetLastError();

            wprintf(
                L"\nError: WaitForSingleObject failed. Error: %lu\n",
                (unsigned long)errorCode
            );

            // A request may still be pending.
            goto cleanup;
        }

        if (waitResult != WAIT_OBJECT_0)
        {
            wprintf(L"\nError: Unexpected wait result.\n");
            goto cleanup;
        }


        // ----------------------------------------
        // Retrieve the completed operation result
        // ----------------------------------------

        BOOL operationSuccess = GetOverlappedResult(
            hDirectory,       // Directory handle
            &overlapped,      // Completed asynchronous operation
            &bytesReturned,   // Address receiving transferred byte count
            FALSE             // Do not wait; event is already signaled
        );

        requestPending = FALSE;


        // ----------------------------------------
        // Handle notification errors
        // ----------------------------------------

        if (!operationSuccess)
        {
            DWORD errorCode = GetLastError();

            if (errorCode == ERROR_NOTIFY_ENUM_DIR)
            {
                wprintf(
                    L"\nWARNING: Notification buffer overflow occurred.\n"
                );

                wprintf(
                    L"Some changes may have been lost. Rescan the directory.\n\n"
                );

                // Start another notification request.
                continue;
            }

            if (errorCode == ERROR_OPERATION_ABORTED)
            {
                wprintf(L"\nNotification operation was cancelled.\n");
                break;
            }

            wprintf(
                L"\nError: Notification operation failed. Error: %lu\n",
                (unsigned long)errorCode
            );

            goto cleanup;
        }


        // ----------------------------------------
        // Check for an empty notification buffer
        // ----------------------------------------

        if (bytesReturned == 0)
        {
            wprintf(
                L"\nWARNING: No notification records were returned.\n"
            );

            wprintf(
                L"Some directory changes may have been lost.\n\n"
            );

            continue;
        }


        // ----------------------------------------
        // Parse all notification records
        // ----------------------------------------

        if (!ProcessNotifications(
                buffer,                 // Notification buffer
                bytesReturned,          // Number of bytes returned
                oldFileName,            // Saved old filename for rename pairing
                BUFFER_SIZE / sizeof(WCHAR)
            ))
        {
            wprintf(L"\nWarning: Notification parsing stopped.\n");
        }
    }


    // --------------------------------------------
    // 12. Monitoring finished
    // --------------------------------------------

    result = 0;

    wprintf(L"\nDirectory monitoring finished.\n");


cleanup:

    // --------------------------------------------
    // 13. Cancel any outstanding operation
    // --------------------------------------------

    if (requestPending)
    {
        wprintf(L"\nCancelling pending notification request...\n");

        CancelPendingOperation(
            hDirectory,       // Directory handle
            hEvent,           // Event associated with the operation
            &overlapped       // Pending OVERLAPPED operation
        );

        requestPending = FALSE;
    }

    // Report an old filename that did not receive its matching new name.
    if (oldFileName[0] != L'\0')
    {
        wprintf(
            L"[RENAMED - UNMATCHED OLD NAME] %ls\n",
            oldFileName
        );
    }


    // --------------------------------------------
    // 14. Release Windows handles
    // --------------------------------------------

    if (hEvent != NULL)
    {
        CloseHandle(hEvent);       // Release the event handle
        hEvent = NULL;
    }

    if (hDirectory != INVALID_HANDLE_VALUE)
    {
        CloseHandle(hDirectory);   // Release the directory handle
        hDirectory = INVALID_HANDLE_VALUE;
    }

    return result;
}
