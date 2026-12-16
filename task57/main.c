
/*
    Build command:
    cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe
*/

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <wctype.h>
#include <errno.h>

#include "config.h"


/* Function declarations */

static BOOL readUserInputs(
    wchar_t *filePath,
    size_t filePathCapacity,
    DWORD *blockSize
);

static BOOL createTestFile(
    const wchar_t *filePath,
    BYTE *expectedData,
    DWORD dataSize
);

static BOOL performOverlappedRead(
    const wchar_t *filePath,
    DWORD blockSize,
    BYTE *readBuffer,
    DWORD *bytesRead,
    double *elapsedMilliseconds
);

static BOOL verifyReadData(
    const BYTE *readBuffer,
    const BYTE *expectedData,
    DWORD bytesRead
);

static void displayResults(
    DWORD requestedBytes,
    DWORD bytesRead,
    BOOL verificationPassed,
    double elapsedMilliseconds
);

static void printWindowsError(
    const wchar_t *operation,
    DWORD errorCode
);


/*
    Function: printWindowsError

    Purpose:
    Displays a Windows API error.

    Parameters:
    operation - Name of the operation that failed.
    errorCode - Windows error code captured using GetLastError().
*/
static void printWindowsError(
    const wchar_t *operation,
    DWORD errorCode
)
{
    wprintf(
        L"\n[ERROR] %ls failed. Windows error code: %lu\n",
        operation,
        errorCode
    );
}


/*
    Function: readUserInputs

    Purpose:
    Reads the file path and requested block size.

    Parameters:
    filePath         - Buffer that stores the user-provided file path.
    filePathCapacity - Maximum number of wide characters in filePath.
    blockSize        - Receives the requested number of bytes to read.
*/
static BOOL readUserInputs(
    wchar_t *filePath,
    size_t filePathCapacity,
    DWORD *blockSize
)
{
    wchar_t blockInput[BLOCK_SIZE_INPUT_MAX];
    wchar_t *endPointer = NULL;

    unsigned long parsedBlockSize;

    wprintf(L"Enter test file path [%ls]: ", DEFAULT_FILE_PATH);

    if (fgetws(filePath, (int)filePathCapacity, stdin) == NULL)
    {
        wprintf(L"\nUnable to read file path.\n");
        return FALSE;
    }

    /* Remove newline characters from the input. */
    filePath[wcscspn(filePath, L"\r\n")] = L'\0';

    /* Use the default path when the user presses Enter. */
    if (filePath[0] == L'\0')
    {
        if (wcscpy_s(
            filePath,
            filePathCapacity,
            DEFAULT_FILE_PATH
        ) != 0)
        {
            wprintf(L"Unable to copy default file path.\n");
            return FALSE;
        }
    }

    wprintf(
        L"Enter block size in bytes [%lu]: ",
        (unsigned long)DEFAULT_BLOCK_SIZE
    );

    if (fgetws(
        blockInput,
        (int)(sizeof(blockInput) / sizeof(blockInput[0])),
        stdin
    ) == NULL)
    {
        wprintf(L"\nUnable to read block size.\n");
        return FALSE;
    }

    /* Remove newline characters from the input. */
    blockInput[wcscspn(blockInput, L"\r\n")] = L'\0';

    /* Use the default block size when the user presses Enter. */
    if (blockInput[0] == L'\0')
    {
        *blockSize = DEFAULT_BLOCK_SIZE;
    }
    else
    {
        errno = 0;

        parsedBlockSize = wcstoul(
            blockInput,
            &endPointer,
            10
        );

        /* Allow trailing whitespace but reject other characters. */
        while (*endPointer != L'\0' && iswspace(*endPointer))
        {
            endPointer++;
        }

        if (errno == ERANGE ||
            endPointer == blockInput ||
            *endPointer != L'\0' ||
            parsedBlockSize == 0 ||
            parsedBlockSize > MAX_BLOCK_SIZE)
        {
            wprintf(
                L"\nInvalid block size. Enter a value between 1 and %lu.\n",
                (unsigned long)MAX_BLOCK_SIZE
            );

            return FALSE;
        }

        *blockSize = (DWORD)parsedBlockSize;
    }

    return TRUE;
}


/*
    Function: createTestFile

    Purpose:
    Creates a binary test file containing predictable data.

    Parameters:
    filePath     - Path where the test file will be created.
    expectedData - Buffer that stores the expected test data.
    dataSize     - Total number of bytes to write into the file.
*/
static BOOL createTestFile(
    const wchar_t *filePath,
    BYTE *expectedData,
    DWORD dataSize
)
{
    HANDLE fileHandle;

    DWORD bytesWritten = 0;
    DWORD errorCode;

    /* Generate a repeating byte pattern. */
    for (DWORD i = 0; i < dataSize; i++)
    {
        expectedData[i] = (BYTE)(i % DATA_PATTERN_MODULUS);
    }

    wprintf(L"\nCreating test file...\n");

    /*
        CreateFileW parameters:
        GENERIC_WRITE         - Open for writing.
        0                     - Do not share the file.
        NULL                  - Default security attributes.
        CREATE_ALWAYS         - Create or overwrite the file.
        FILE_ATTRIBUTE_NORMAL - Normal file attributes.
        NULL                  - No template file.
    */
    fileHandle = CreateFileW(
        filePath,
        GENERIC_WRITE,
        0,
        NULL,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );

    if (fileHandle == INVALID_HANDLE_VALUE)
    {
        errorCode = GetLastError();
        printWindowsError(L"CreateFileW (write)", errorCode);
        return FALSE;
    }

    /* Write the generated binary data synchronously. */
    if (!WriteFile(
        fileHandle,
        expectedData,
        dataSize,
        &bytesWritten,
        NULL
    ))
    {
        errorCode = GetLastError();

        printWindowsError(L"WriteFile", errorCode);

        CloseHandle(fileHandle);
        return FALSE;
    }

    if (bytesWritten != dataSize)
    {
        wprintf(L"\nIncomplete test file write.\n");

        CloseHandle(fileHandle);
        return FALSE;
    }

    if (!CloseHandle(fileHandle))
    {
        errorCode = GetLastError();
        printWindowsError(L"CloseHandle (write)", errorCode);
        return FALSE;
    }

    wprintf(
        L"Test file created successfully: %lu bytes\n",
        bytesWritten
    );

    return TRUE;
}


/*
    Function: performOverlappedRead

    Purpose:
    Opens the test file and performs one asynchronous read operation.

    Parameters:
    filePath             - Path of the test file to read.
    blockSize            - Number of bytes requested by the user.
    readBuffer           - Buffer that receives the file data.
    bytesRead            - Receives the actual number of bytes read.
    elapsedMilliseconds  - Receives the total read completion time.
*/
static BOOL performOverlappedRead(
    const wchar_t *filePath,
    DWORD blockSize,
    BYTE *readBuffer,
    DWORD *bytesRead,
    double *elapsedMilliseconds
)
{
    HANDLE fileHandle = INVALID_HANDLE_VALUE;
    HANDLE eventHandle = NULL;

    OVERLAPPED overlapped = { 0 };

    LARGE_INTEGER startTime;
    LARGE_INTEGER endTime;
    LARGE_INTEGER frequency;

    DWORD errorCode = ERROR_SUCCESS;
    DWORD waitResult;

    BOOL readResult;
    BOOL operationSuccessful = FALSE;

    *bytesRead = 0;
    *elapsedMilliseconds = 0.0;

    /*
        Open the file for overlapped reading.

        FILE_FLAG_OVERLAPPED enables asynchronous I/O.
    */
    fileHandle = CreateFileW(
        filePath,
        GENERIC_READ,
        FILE_SHARE_READ,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED,
        NULL
    );

    if (fileHandle == INVALID_HANDLE_VALUE)
    {
        errorCode = GetLastError();
        printWindowsError(L"CreateFileW (read)", errorCode);
        return FALSE;
    }

    /*
        Create an auto-reset event.

        NULL  - Default security attributes.
        FALSE - Auto-reset event.
        FALSE - Initially non-signaled.
        NULL  - Unnamed event.
    */
    eventHandle = CreateEventW(
        NULL,
        FALSE,
        FALSE,
        NULL
    );

    if (eventHandle == NULL)
    {
        errorCode = GetLastError();
        printWindowsError(L"CreateEventW", errorCode);
        goto cleanup;
    }

    /*
        Associate the event with the OVERLAPPED structure.
        The file offset is zero, so reading starts at the beginning.
    */
    overlapped.hEvent = eventHandle;

    /* Obtain the high-resolution timer frequency. */
    if (!QueryPerformanceFrequency(&frequency))
    {
        errorCode = GetLastError();
        printWindowsError(L"QueryPerformanceFrequency", errorCode);
        goto cleanup;
    }

    /* Record the starting time. */
    if (!QueryPerformanceCounter(&startTime))
    {
        errorCode = GetLastError();
        printWindowsError(L"QueryPerformanceCounter (start)", errorCode);
        goto cleanup;
    }

    wprintf(L"\nSubmitting asynchronous read...\n");

    /*
        Submit the asynchronous read request.

        hFile                  - File handle.
        lpBuffer               - Destination buffer.
        nNumberOfBytesToRead   - Requested block size.
        lpNumberOfBytesRead    - NULL for overlapped I/O.
        lpOverlapped            - Overlapped operation information.
    */
    readResult = ReadFile(
        fileHandle,
        readBuffer,
        blockSize,
        NULL,
        &overlapped
    );

    if (!readResult)
    {
        /* Capture the error immediately after ReadFile fails. */
        errorCode = GetLastError();

        if (errorCode != ERROR_IO_PENDING)
        {
            printWindowsError(L"ReadFile", errorCode);
            goto cleanup;
        }

        wprintf(L"Read operation is pending...\n");
        wprintf(L"Waiting for completion event...\n");

        /* Wait until Windows signals that the operation has completed. */
        waitResult = WaitForSingleObject(
            eventHandle,
            INFINITE
        );

        if (waitResult != WAIT_OBJECT_0)
        {
            if (waitResult == WAIT_FAILED)
            {
                errorCode = GetLastError();
            }
            else
            {
                errorCode = ERROR_GEN_FAILURE;
            }

            printWindowsError(L"WaitForSingleObject", errorCode);

            /*
                A read may still be pending after a wait failure.
                Request cancellation and wait for its final completion
                before allowing the buffer and OVERLAPPED to go out of scope.
            */
            CancelIoEx(fileHandle, &overlapped);

            {
                DWORD ignoredBytes = 0;

                GetOverlappedResult(
                    fileHandle,
                    &overlapped,
                    &ignoredBytes,
                    TRUE
                );
            }

            goto cleanup;
        }
    }
    else
    {
        wprintf(L"Read operation completed immediately.\n");
    }

    /*
        Retrieve the final operation result.

        FALSE is used because:
        - An immediate completion has already occurred, or
        - We have already waited for the completion event.
    */
    if (!GetOverlappedResult(
        fileHandle,
        &overlapped,
        bytesRead,
        FALSE
    ))
    {
        errorCode = GetLastError();

        if (errorCode == ERROR_HANDLE_EOF)
        {
            *bytesRead = 0;
        }
        else
        {
            printWindowsError(L"GetOverlappedResult", errorCode);
            goto cleanup;
        }
    }

    /* Record the ending time after retrieving the result. */
    if (!QueryPerformanceCounter(&endTime))
    {
        errorCode = GetLastError();
        printWindowsError(L"QueryPerformanceCounter (end)", errorCode);
        goto cleanup;
    }

    /* Convert counter ticks into milliseconds. */
    *elapsedMilliseconds =
        ((double)(endTime.QuadPart - startTime.QuadPart) /
         (double)frequency.QuadPart) *
        MILLISECONDS_PER_SECOND;

    operationSuccessful = TRUE;

cleanup:

    /*
        All operations must be complete before these handles
        and the OVERLAPPED structure are released.
    */
    if (eventHandle != NULL)
    {
        if (!CloseHandle(eventHandle))
        {
            errorCode = GetLastError();
            printWindowsError(L"CloseHandle (event)", errorCode);
            operationSuccessful = FALSE;
        }
    }

    if (fileHandle != INVALID_HANDLE_VALUE)
    {
        if (!CloseHandle(fileHandle))
        {
            errorCode = GetLastError();
            printWindowsError(L"CloseHandle (file)", errorCode);
            operationSuccessful = FALSE;
        }
    }

    return operationSuccessful;
}


/*
    Function: verifyReadData

    Purpose:
    Compares the received bytes with the expected test data.

    Parameters:
    readBuffer    - Buffer containing the bytes read from the file.
    expectedData  - Buffer containing the original generated data.
    bytesRead     - Number of bytes that were actually received.
*/
static BOOL verifyReadData(
    const BYTE *readBuffer,
    const BYTE *expectedData,
    DWORD bytesRead
)
{
    for (DWORD i = 0; i < bytesRead; i++)
    {
        if (readBuffer[i] != expectedData[i])
        {
            wprintf(
                L"\nData mismatch at byte position %lu.\n",
                i
            );

            return FALSE;
        }
    }

    return TRUE;
}


/*
    Function: displayResults

    Purpose:
    Displays the asynchronous read results.

    Parameters:
    requestedBytes       - Number of bytes requested by the user.
    bytesRead            - Actual number of bytes transferred.
    verificationPassed   - TRUE if received data matches expected data.
    elapsedMilliseconds  - Total time taken for the read operation.
*/
static void displayResults(
    DWORD requestedBytes,
    DWORD bytesRead,
    BOOL verificationPassed,
    double elapsedMilliseconds
)
{
    wprintf(L"\n========== READ RESULTS ==========\n");

    wprintf(
        L"Bytes requested      : %lu\n",
        requestedBytes
    );

    wprintf(
        L"Bytes read           : %lu\n",
        bytesRead
    );

    wprintf(
        L"Completion time      : %.3f ms\n",
        elapsedMilliseconds
    );

    if (bytesRead == 0)
    {
        wprintf(L"Read status          : No data available (EOF)\n");
    }
    else if (bytesRead < requestedBytes)
    {
        wprintf(L"Read status          : Short read (EOF reached)\n");
    }
    else
    {
        wprintf(L"Read status          : Full read\n");
    }

    wprintf(
        L"Data verification    : %ls\n",
        verificationPassed ? L"PASSED" : L"FAILED"
    );

    wprintf(L"==================================\n");
}


/*
    Function: main

    Purpose:
    Coordinates the complete asynchronous file reader workflow.

    Parameters:
    None.
*/
int main(void)
{
    wchar_t filePath[FILE_PATH_MAX];

    BYTE expectedData[TEST_FILE_SIZE];

    BYTE *readBuffer = NULL;

    DWORD blockSize = 0;
    DWORD bytesRead = 0;

    double elapsedMilliseconds = 0.0;

    BOOL verificationPassed = FALSE;

    wprintf(L"====================================\n");
    wprintf(L"     ASYNCHRONOUS FILE READER\n");
    wprintf(L"====================================\n");

    /* Step 1: Read user inputs. */
    if (!readUserInputs(
        filePath,
        FILE_PATH_MAX,
        &blockSize
    ))
    {
        return EXIT_FAILURE;
    }

    wprintf(L"\nTest file size : %lu bytes\n", TEST_FILE_SIZE);
    wprintf(L"Requested read : %lu bytes\n", blockSize);

    wprintf(
        L"\nWARNING: The selected test file will be created or overwritten.\n"
    );

    /* Step 2: Create the predictable binary test file. */
    if (!createTestFile(
        filePath,
        expectedData,
        TEST_FILE_SIZE
    ))
    {
        return EXIT_FAILURE;
    }

    /* Step 3: Allocate a buffer for the requested read size. */
    readBuffer = (BYTE *)malloc(blockSize);

    if (readBuffer == NULL)
    {
        wprintf(L"\nUnable to allocate read buffer.\n");
        return EXIT_FAILURE;
    }

    /* Step 4: Perform the asynchronous read. */
    if (!performOverlappedRead(
        filePath,
        blockSize,
        readBuffer,
        &bytesRead,
        &elapsedMilliseconds
    ))
    {
        free(readBuffer);
        return EXIT_FAILURE;
    }

    /* Step 5: Verify the received data. */
    verificationPassed = verifyReadData(
        readBuffer,
        expectedData,
        bytesRead
    );

    /* Step 6: Display the final results. */
    displayResults(
        blockSize,
        bytesRead,
        verificationPassed,
        elapsedMilliseconds
    );

    /* Step 7: Release dynamically allocated memory. */
    free(readBuffer);

    wprintf(L"\nProgram completed.\n");

    return verificationPassed ? EXIT_SUCCESS : EXIT_FAILURE;
}
