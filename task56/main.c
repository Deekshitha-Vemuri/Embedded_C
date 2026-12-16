
/*
    Task 56 - Process Creation and Timeout Supervisor

    Build command (MSVC):
    cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe
*/

#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <errno.h>

#include <io.h>
#include <fcntl.h>

#include "config.h"


/* Supervisor result types */
typedef enum
{
    SUPERVISION_COMPLETED,
    SUPERVISION_FORCED_TIMEOUT,
    SUPERVISION_ERROR

} SupervisionResult;


/* Function declarations */

static BOOL readInputLine(
    /* Prompt displayed to the user */
    const wchar_t *prompt,

    /* Buffer that receives user input */
    wchar_t *buffer,

    /* Number of wchar_t elements available */
    size_t capacity
);

static void trimWhitespace(
    /* Input string to trim */
    wchar_t *text
);

static BOOL readExecutablePath(
    /* Buffer that receives executable path */
    wchar_t *executablePath,

    /* Capacity of executable path buffer */
    size_t capacity
);

static BOOL readArguments(
    /* Buffer that receives command-line arguments */
    wchar_t *arguments,

    /* Capacity of argument buffer */
    size_t capacity
);

static BOOL readTimeout(
    /* Pointer that receives timeout in seconds */
    unsigned long long *timeoutSeconds
);

static BOOL validateExecutable(
    /* Executable path to validate */
    const wchar_t *executablePath
);

static BOOL buildCommandLine(
    /* Executable path */
    const wchar_t *executablePath,

    /* Optional command-line arguments */
    const wchar_t *arguments,

    /* Writable buffer for the complete command line */
    wchar_t *commandLine,

    /* Capacity of command-line buffer */
    size_t capacity
);

static SupervisionResult superviseChildProcess(
    /* Handle of the child process */
    HANDLE processHandle,

    /* Maximum waiting time in milliseconds */
    DWORD timeoutMs,

    /* Receives the child's exit code */
    DWORD *exitCode
);

static BOOL cleanupHandles(
    /* Process information containing acquired handles */
    PROCESS_INFORMATION *processInfo
);

static void printWindowsError(
    /* Description of the failed operation */
    const wchar_t *operation,

    /* Windows error code */
    DWORD errorCode
);


/* ---------------------------------------------------------
   Function: trimWhitespace()

   Removes leading and trailing whitespace.
   --------------------------------------------------------- */

static void trimWhitespace(wchar_t *text)
{
    size_t start = 0;
    size_t end = wcslen(text);

    while (start < end && iswspace(text[start]))
    {
        start++;
    }

    while (end > start && iswspace(text[end - 1]))
    {
        end--;
    }

    memmove(
        text,
        text + start,
        (end - start) * sizeof(wchar_t)
    );

    text[end - start] = L'\0';
}

static BOOL readInputLine(
    const wchar_t *prompt,
    wchar_t *buffer,
    size_t capacity
)
{
    if (capacity < 2 || capacity > INT_MAX)
    {
        fwprintf(stderr, L"Invalid input buffer capacity.\n");
        return FALSE;
    }

    wprintf(L"%ls", prompt);
    fflush(stdout);

    if (fgetws(buffer, (int)capacity, stdin) == NULL)
    {
        fwprintf(stderr, L"\nUnable to read user input.\n");
        return FALSE;
    }

    size_t length = wcslen(buffer);

    /*
       If no newline was read and input has not ended,
       the input may exceed the available buffer.
    */

    if (length > 0 &&
        buffer[length - 1] != L'\n' &&
        !feof(stdin))
    {
        wint_t ch;

        while ((ch = fgetwc(stdin)) != L'\n' &&
               ch != WEOF)
        {
            /* Discard the remaining oversized input. */
        }

        fwprintf(stderr, L"Input exceeds the allowed length.\n");

        return FALSE;
    }

    /* Remove newline characters. */

    length = wcslen(buffer);

    while (length > 0 &&
           (buffer[length - 1] == L'\n' ||
            buffer[length - 1] == L'\r'))
    {
        buffer[--length] = L'\0';
    }

    trimWhitespace(buffer);

    return TRUE;
}


/* ---------------------------------------------------------
   Function: readExecutablePath()

   Reads executable path.
   Uses config.h default when input is empty.
   --------------------------------------------------------- */

static BOOL readExecutablePath(
    wchar_t *executablePath,
    size_t capacity
)
{
    wchar_t input[INPUT_BUFFER_MAX];

    if (!readInputLine(
            L"Enter executable path [" DEFAULT_EXECUTABLE_PATH L"]: ",
            input,
            INPUT_BUFFER_MAX))
    {
        return FALSE;
    }

    if (input[0] == L'\0')
    {
        if (wcslen(DEFAULT_EXECUTABLE_PATH) >= capacity)
        {
            fwprintf(stderr, L"Default executable path is too long.\n");
            return FALSE;
        }

        wcscpy(executablePath, DEFAULT_EXECUTABLE_PATH);
    }
    else
    {
        if (wcslen(input) >= capacity)
        {
            fwprintf(stderr, L"Executable path is too long.\n");
            return FALSE;
        }

        wcscpy(executablePath, input);
    }

    return TRUE;
}


/* ---------------------------------------------------------
   Function: readArguments()

   Reads optional command-line arguments.

   Empty input:
       Uses default arguments.

   Enter "":
       Launches executable without arguments.
   --------------------------------------------------------- */

static BOOL readArguments(
    wchar_t *arguments,
    size_t capacity
)
{
    wchar_t input[INPUT_BUFFER_MAX];

    if (!readInputLine(
            L"Enter arguments [" DEFAULT_ARGUMENTS L"]: ",
            input,
            INPUT_BUFFER_MAX))
    {
        return FALSE;
    }

    if (input[0] == L'\0')
    {
        if (wcslen(DEFAULT_ARGUMENTS) >= capacity)
        {
            fwprintf(stderr, L"Default arguments are too long.\n");
            return FALSE;
        }

        wcscpy(arguments, DEFAULT_ARGUMENTS);
    }
    else if (wcscmp(input, L"\"\"") == 0)
    {
        arguments[0] = L'\0';
    }
    else
    {
        if (wcslen(input) >= capacity)
        {
            fwprintf(stderr, L"Arguments are too long.\n");
            return FALSE;
        }

        wcscpy(arguments, input);
    }

    return TRUE;
}


/* ---------------------------------------------------------
   Function: readTimeout()

   Reads timeout in seconds.
   Validates numeric input and allowed limits.
   --------------------------------------------------------- */

static BOOL readTimeout(
    unsigned long long *timeoutSeconds
)
{
    wchar_t input[INPUT_BUFFER_MAX];

    unsigned long long value;

    wchar_t *endPointer = NULL;

    if (!readInputLine(
            L"Enter timeout in seconds [5]: ",
            input,
            INPUT_BUFFER_MAX))
    {
        return FALSE;
    }

    /* Use configured default when input is empty. */

    if (input[0] == L'\0')
    {
        value = DEFAULT_TIMEOUT_SECONDS;
    }
    else
    {
        /* Reject non-numeric characters and signs. */

        for (size_t i = 0; input[i] != L'\0'; i++)
        {
            if (input[i] < L'0' || input[i] > L'9')
            {
                fwprintf(stderr, L"Timeout must contain digits only.\n");
                return FALSE;
            }
        }

        errno = 0;

        value = wcstoull(input, &endPointer, 10);

        if (errno == ERANGE ||
            endPointer == input ||
            *endPointer != L'\0')
        {
            fwprintf(stderr, L"Invalid timeout value.\n");
            return FALSE;
        }
    }

    if (value < TIMEOUT_MIN_SECONDS ||
        value > TIMEOUT_MAX_SECONDS)
    {
        fwprintf(
            stderr,
            L"Timeout must be between %llu and %llu seconds.\n",
            TIMEOUT_MIN_SECONDS,
            TIMEOUT_MAX_SECONDS
        );

        return FALSE;
    }

    *timeoutSeconds = value;

    return TRUE;
}


/* ---------------------------------------------------------
   Function: validateExecutable()

   Checks whether the executable exists and is not a directory.

   CreateProcessW() performs the final executable validation.
   --------------------------------------------------------- */

static BOOL validateExecutable(
    const wchar_t *executablePath
)
{
    DWORD attributes = GetFileAttributesW(executablePath);

    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        DWORD errorCode = GetLastError();

        printWindowsError(
            L"GetFileAttributesW",
            errorCode
        );

        return FALSE;
    }

    if (attributes & FILE_ATTRIBUTE_DIRECTORY)
    {
        fwprintf(stderr, L"The specified path is a directory.\n");
        return FALSE;
    }

    return TRUE;
}


/* ---------------------------------------------------------
   Function: buildCommandLine()

   Builds a writable command-line buffer.

   The executable is quoted to support paths containing spaces.
   --------------------------------------------------------- */

static BOOL buildCommandLine(
    const wchar_t *executablePath,
    const wchar_t *arguments,
    wchar_t *commandLine,
    size_t capacity
)
{
    size_t executableLength = wcslen(executablePath);
    size_t argumentsLength = wcslen(arguments);

    size_t requiredLength =
        executableLength + 2 + 1;

    if (argumentsLength > 0)
    {
        requiredLength += argumentsLength + 1;
    }

    if (requiredLength > capacity ||
        requiredLength > COMMAND_LINE_MAX)
    {
        fwprintf(stderr, L"Command line exceeds the allowed length.\n");
        return FALSE;
    }

    size_t position = 0;

    commandLine[position++] = L'"';

    memcpy(
        commandLine + position,
        executablePath,
        executableLength * sizeof(wchar_t)
    );

    position += executableLength;

    commandLine[position++] = L'"';

    if (argumentsLength > 0)
    {
        commandLine[position++] = L' ';

        memcpy(
            commandLine + position,
            arguments,
            argumentsLength * sizeof(wchar_t)
        );

        position += argumentsLength;
    }

    commandLine[position] = L'\0';

    return TRUE;
}


/* ---------------------------------------------------------
   Function: superviseChildProcess()

   Waits for the child process.

   Returns:
       SUPERVISION_COMPLETED
       SUPERVISION_FORCED_TIMEOUT
       SUPERVISION_ERROR
   --------------------------------------------------------- */

static SupervisionResult superviseChildProcess(
    HANDLE processHandle,
    DWORD timeoutMs,
    DWORD *exitCode
)
{
    DWORD waitResult;

    waitResult = WaitForSingleObject(
        processHandle,
        timeoutMs
    );

    /* Child completed within the timeout. */

    if (waitResult == WAIT_OBJECT_0)
    {
        if (!GetExitCodeProcess(processHandle, exitCode))
        {
            DWORD errorCode = GetLastError();

            printWindowsError(
                L"GetExitCodeProcess",
                errorCode
            );

            return SUPERVISION_ERROR;
        }

        return SUPERVISION_COMPLETED;
    }

    /* Child exceeded the timeout. */

    if (waitResult == WAIT_TIMEOUT)
    {
        wprintf(L"\nTimeout expired. Requesting child termination...\n");

        if (!TerminateProcess(
                processHandle,
                TIMEOUT_EXIT_CODE))
        {
            DWORD errorCode = GetLastError();

            /*
               The child might have exited between the timeout
               result and the termination request.

               Check whether it has already completed.
            */

            waitResult = WaitForSingleObject(
                processHandle,
                0
            );

            if (waitResult == WAIT_OBJECT_0)
            {
                if (!GetExitCodeProcess(processHandle, exitCode))
                {
                    printWindowsError(
                        L"GetExitCodeProcess",
                        GetLastError()
                    );

                    return SUPERVISION_ERROR;
                }

                return SUPERVISION_COMPLETED;
            }

            printWindowsError(
                L"TerminateProcess",
                errorCode
            );

            return SUPERVISION_ERROR;
        }

        /*
           TerminateProcess() is asynchronous.
           Wait until actual process termination is confirmed.
        */

        waitResult = WaitForSingleObject(
            processHandle,
            INFINITE
        );

        if (waitResult == WAIT_OBJECT_0)
        {
            return SUPERVISION_FORCED_TIMEOUT;
        }

        if (waitResult == WAIT_FAILED)
        {
            printWindowsError(
                L"WaitForSingleObject after termination",
                GetLastError()
            );

            return SUPERVISION_ERROR;
        }

        fwprintf(
            stderr,
            L"Unexpected result while confirming child termination.\n"
        );

        return SUPERVISION_ERROR;
    }

    /* Waiting operation failed. */

    if (waitResult == WAIT_FAILED)
    {
        DWORD errorCode = GetLastError();

        printWindowsError(
            L"WaitForSingleObject",
            errorCode
        );

        return SUPERVISION_ERROR;
    }

    fwprintf(stderr, L"Unexpected wait result: %lu\n", waitResult);

    return SUPERVISION_ERROR;
}


/* ---------------------------------------------------------
   Function: cleanupHandles()

   Closes all successfully acquired process and thread handles.
   --------------------------------------------------------- */

static BOOL cleanupHandles(
    PROCESS_INFORMATION *processInfo
)
{
    BOOL cleanupSuccessful = TRUE;

    if (processInfo->hThread != NULL)
    {
        if (!CloseHandle(processInfo->hThread))
        {
            printWindowsError(
                L"CloseHandle (thread)",
                GetLastError()
            );

            cleanupSuccessful = FALSE;
        }
        else
        {
            processInfo->hThread = NULL;
        }
    }

    if (processInfo->hProcess != NULL)
    {
        if (!CloseHandle(processInfo->hProcess))
        {
            printWindowsError(
                L"CloseHandle (process)",
                GetLastError()
            );

            cleanupSuccessful = FALSE;
        }
        else
        {
            processInfo->hProcess = NULL;
        }
    }

    return cleanupSuccessful;
}


/* ---------------------------------------------------------
   Function: printWindowsError()

   Displays Windows API error information.
   --------------------------------------------------------- */

static void printWindowsError(
    const wchar_t *operation,
    DWORD errorCode
)
{
    fwprintf(
        stderr,
        L"\nERROR: %ls failed. Windows error code: %lu\n",
        operation,
        errorCode
    );
}


/* ---------------------------------------------------------
   Function: main()

   Main application entry point.
   --------------------------------------------------------- */

int main(void)
{
    wchar_t executablePath[EXECUTABLE_PATH_MAX];

    wchar_t arguments[ARGUMENTS_MAX];

    wchar_t commandLine[COMMAND_LINE_MAX];

    unsigned long long timeoutSeconds = 0;

    DWORD timeoutMs = 0;

    DWORD exitCode = 0;

    STARTUPINFOW startupInfo = { 0 };

    PROCESS_INFORMATION processInfo = { 0 };

    SupervisionResult result;

    BOOL cleanupSuccessful;

    /* Enable Unicode input and output for Windows console. */

    if (_setmode(_fileno(stdin), _O_U16TEXT) == -1 ||
        _setmode(_fileno(stdout), _O_U16TEXT) == -1 ||
        _setmode(_fileno(stderr), _O_U16TEXT) == -1)
    {
        fprintf(stderr, "Unable to configure Unicode console mode.\n");
        return EXIT_FAILURE;
    }

    wprintf(L"\n========== PROCESS SUPERVISOR ==========\n\n");

    /* Step 1: Read executable path. */

    if (!readExecutablePath(
            executablePath,
            EXECUTABLE_PATH_MAX))
    {
        return EXIT_FAILURE;
    }

    /* Step 2: Read command-line arguments. */

    if (!readArguments(
            arguments,
            ARGUMENTS_MAX))
    {
        return EXIT_FAILURE;
    }

    /* Step 3: Read timeout. */

    if (!readTimeout(&timeoutSeconds))
    {
        return EXIT_FAILURE;
    }

    /* Step 4: Validate executable. */

    if (!validateExecutable(executablePath))
    {
        return EXIT_FAILURE;
    }

    /* Step 5: Convert timeout into milliseconds. */

    timeoutMs = (DWORD)(
        timeoutSeconds * MILLISECONDS_PER_SECOND
    );

    /* Step 6: Construct writable command line. */

    if (!buildCommandLine(
            executablePath,
            arguments,
            commandLine,
            COMMAND_LINE_MAX))
    {
        return EXIT_FAILURE;
    }

    wprintf(L"\n========== PROCESS DETAILS ==========\n");

    wprintf(L"Executable : %ls\n", executablePath);

    wprintf(
        L"Arguments  : %ls\n",
        arguments[0] ? arguments : L"(none)"
    );

    wprintf(
        L"Timeout    : %llu seconds\n",
        timeoutSeconds
    );

    /* Step 7: Initialize startup information. */

    startupInfo.cb = sizeof(STARTUPINFOW);

    wprintf(L"\nCreating child process...\n");

    /*
       Step 8: Create the child process.

       lpApplicationName:
           Executable path.

       lpCommandLine:
           Writable command-line buffer.

       Other parameters use default settings.
    */

    if (!CreateProcessW(
            executablePath,
            commandLine,
            NULL,
            NULL,
            FALSE,
            0,
            NULL,
            NULL,
            &startupInfo,
            &processInfo))
    {
        DWORD errorCode = GetLastError();

        printWindowsError(
            L"CreateProcessW",
            errorCode
        );

        return EXIT_FAILURE;
    }

    wprintf(L"Child process created successfully.\n");

    wprintf(
        L"Child PID: %lu\n",
        processInfo.dwProcessId
    );

    /* Step 9: Close unused primary thread handle. */

    if (CloseHandle(processInfo.hThread))
    {
        processInfo.hThread = NULL;
    }
    else
    {
        printWindowsError(
            L"CloseHandle (thread)",
            GetLastError()
        );

        /*
           Keep the handle in PROCESS_INFORMATION.
           cleanupHandles() will attempt to close it again.
        */
    }

    /* Step 10: Supervise the child process. */

    wprintf(L"\nWaiting for child process...\n");

    result = superviseChildProcess(
        processInfo.hProcess,
        timeoutMs,
        &exitCode
    );

    /* Step 11: Display supervision result. */

    wprintf(L"\n========== FINAL RESULT ==========\n");

    switch (result)
    {
        case SUPERVISION_COMPLETED:

            wprintf(L"result=COMPLETED\n");

            wprintf(L"exit_code=%lu\n", exitCode);

            if (exitCode == 0)
            {
                wprintf(L"Child completed with success status.\n");
            }
            else
            {
                wprintf(L"Child returned a nonzero exit code.\n");
            }

            break;

        case SUPERVISION_FORCED_TIMEOUT:

            wprintf(L"result=FORCED_TIMEOUT\n");

            wprintf(
                L"termination_exit_code=%u\n",
                TIMEOUT_EXIT_CODE
            );

            break;

        case SUPERVISION_ERROR:

            wprintf(L"result=SUPERVISION_ERROR\n");

            break;
    }

    /* Step 12: Release acquired handles. */

    cleanupSuccessful = cleanupHandles(&processInfo);

    if (cleanupSuccessful)
    {
        wprintf(L"\nAll acquired handles closed successfully.\n");
    }
    else
    {
        fwprintf(stderr, L"\nSome handles could not be closed.\n");
    }

    wprintf(L"\nProcess supervisor finished.\n");

    if (result == SUPERVISION_ERROR || !cleanupSuccessful)
    {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
