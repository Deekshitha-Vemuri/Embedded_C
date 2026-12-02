
/*
    Task 44: Clipboard Text Inspector

    Description:
    Reads Unicode text from the Windows clipboard,
    calculates its length, and displays a safe preview.

    MSVC Build Command:
    cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe /link user32.lib
*/

#include <windows.h>  // Windows clipboard and memory APIs
#include <stdio.h>    // Console input and output
#include <wchar.h>    // Wide-character string functions

// Maximum number of wide characters in our preview buffer.
// One position is reserved for the null terminator.
#define PREVIEW_CAPACITY 64


int main(void)
{
    // ------------------------------------------------
    // 1. Declare variables
    // ------------------------------------------------

    HANDLE hClipboardData = NULL;       // Handle to clipboard data
    HGLOBAL hClipboardMemory = NULL;    // Handle used by Global memory APIs

    wchar_t *clipboardText = NULL;      // Pointer to clipboard text

    wchar_t preview[PREVIEW_CAPACITY] = { L'\0' };

    SIZE_T memorySize = 0;              // Clipboard memory size in bytes
    size_t maxElements = 0;             // Maximum wchar_t elements in memory
    size_t sourceLength = 0;            // Original text length
    size_t copyLength = 0;              // Number of elements copied to preview

    BOOL clipboardOpened = FALSE;
    BOOL memoryLocked = FALSE;
    BOOL textReady = FALSE;

    int result = 1;                     // 0 = success, 1 = failure


    // ------------------------------------------------
    // 2. Ask the user to copy some text
    // ------------------------------------------------

    wprintf(L"Clipboard Text Inspector\n\n");
    wprintf(L"Copy some text and press Enter to inspect it...\n");

    getchar();


    // ------------------------------------------------
    // 3. Open the Windows clipboard
    // ------------------------------------------------

    if (!OpenClipboard(NULL))   // NULL: This console program does not provide an owner window
    {
        DWORD errorCode = GetLastError();

        wprintf(L"\nError: Unable to open the clipboard. Error code: %lu\n",
                (unsigned long)errorCode);

        goto cleanup;
    }

    clipboardOpened = TRUE;


    // ------------------------------------------------
    // 4. Check whether Unicode text is available
    // ------------------------------------------------

    if (!IsClipboardFormatAvailable(CF_UNICODETEXT))  // CF_UNICODETEXT: Request Unicode text format
    {
        wprintf(L"\nClipboard does not contain Unicode text.\n");
        goto cleanup;
    }


    // ------------------------------------------------
    // 5. Retrieve the clipboard data handle
    // ------------------------------------------------

    hClipboardData = GetClipboardData(CF_UNICODETEXT); // CF_UNICODETEXT: Retrieve Unicode text data

    if (hClipboardData == NULL)
    {
        DWORD errorCode = GetLastError();

        wprintf(L"\nError: Unable to retrieve clipboard data. Error code: %lu\n",
                (unsigned long)errorCode);

        goto cleanup;
    }

    // GetClipboardData returns a handle, not a direct text pointer.
    // Convert it to HGLOBAL for the Global memory APIs.
    hClipboardMemory = (HGLOBAL)hClipboardData;


    // ------------------------------------------------
    // 6. Find the allocated memory size
    // ------------------------------------------------

    memorySize = GlobalSize(hClipboardMemory); // hClipboardMemory: Handle to clipboard memory

    if (memorySize == 0)
    {
        wprintf(L"\nError: Clipboard memory size is zero or unavailable.\n");
        goto cleanup;
    }

    // Convert the memory size from bytes into wchar_t elements.
    maxElements = memorySize / sizeof(wchar_t);

    if (maxElements == 0)
    {
        wprintf(L"\nError: Clipboard memory is too small for Unicode text.\n");
        goto cleanup;
    }


    // ------------------------------------------------
    // 7. Lock the clipboard memory
    // ------------------------------------------------

    clipboardText = (wchar_t *)GlobalLock(hClipboardMemory); // hClipboardMemory: Memory handle to lock

    if (clipboardText == NULL)
    {
        DWORD errorCode = GetLastError();

        wprintf(L"\nError: Unable to lock clipboard memory. Error code: %lu\n",
                (unsigned long)errorCode);

        goto cleanup;
    }

    memoryLocked = TRUE;


    // ------------------------------------------------
    // 8. Find the null terminator safely
    // ------------------------------------------------

    // Do not use wcslen() directly.
    // First make sure we never read beyond allocated memory.

    while (sourceLength < maxElements &&
           clipboardText[sourceLength] != L'\0')
    {
        sourceLength++;
    }

    // A valid Unicode clipboard string must contain a null terminator.
    if (sourceLength == maxElements)
    {
        wprintf(L"\nError: Clipboard text is not properly terminated.\n");
        goto cleanup;
    }


    // ------------------------------------------------
    // 9. Copy a bounded preview into our own buffer
    // ------------------------------------------------

    copyLength = sourceLength;

    // Keep one position available for the null terminator.
    if (copyLength >= PREVIEW_CAPACITY)
    {
        copyLength = PREVIEW_CAPACITY - 1;
    }

    // Copy only the allowed number of wide characters.
    // wmemcpy() does not add a null terminator.
    wmemcpy(preview, clipboardText, copyLength);

    // Add the null terminator manually.
    preview[copyLength] = L'\0';

    textReady = TRUE;
    result = 0;


    // ------------------------------------------------
    // 10. Release resources
    // ------------------------------------------------

cleanup:

    // Unlock clipboard memory if GlobalLock succeeded.
    if (memoryLocked)
    {
        // Clear the previous error so we can check GlobalUnlock correctly.
        SetLastError(ERROR_SUCCESS); // ERROR_SUCCESS: Set last-error value to zero

        BOOL stillLocked = GlobalUnlock(hClipboardMemory); // hClipboardMemory: Memory handle to unlock

        DWORD unlockError = GetLastError();

        // FALSE with ERROR_SUCCESS means the lock count reached zero.
        // FALSE with another error means GlobalUnlock failed.
        if (!stillLocked && unlockError != ERROR_SUCCESS)
        {
            wprintf(L"\nWarning: Unable to unlock clipboard memory. Error code: %lu\n",
                    (unsigned long)unlockError);

            result = 1;
            textReady = FALSE;
        }

        // Our GlobalLock call has now been matched with GlobalUnlock.
        memoryLocked = FALSE;
    }

    // Close the clipboard if OpenClipboard succeeded.
    if (clipboardOpened)
    {
        if (!CloseClipboard())  // No arguments: Release clipboard access
        {
            DWORD errorCode = GetLastError();

            wprintf(L"\nWarning: Unable to close clipboard. Error code: %lu\n",
                    (unsigned long)errorCode);

            result = 1;
            textReady = FALSE;
        }

        clipboardOpened = FALSE;
    }


    // ------------------------------------------------
    // 11. Display the result
    // ------------------------------------------------

    if (textReady && result == 0)
    {
        wprintf(L"\n----------------------------------\n");
        wprintf(L"Clipboard Inspection Result\n");
        wprintf(L"----------------------------------\n");

        wprintf(L"Text length : %zu\n", sourceLength);
        wprintf(L"Preview     : %ls\n", preview);

        if (sourceLength > copyLength)
        {
            wprintf(L"Note        : Preview truncated to %zu elements.\n",
                    copyLength);
        }

        wprintf(L"----------------------------------\n");
    }

    return result;
}
