
/*
    Task 42: Raw Keyboard Event Visualizer

    Build command (MSVC Developer Command Prompt):

  cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe /link user32.lib

    Run:

    main.exe
*/

// Required headers
#include <stdio.h>      // printf(), fprintf()
#include <stdlib.h>     // EXIT_SUCCESS, EXIT_FAILURE
#include <windows.h>    // Windows API, window and message structures


// Window class name
#define WINDOW_CLASS_NAME "KeyboardVisualizerClass"

// Window title
#define WINDOW_TITLE "Raw Keyboard Event Visualizer"


// Global application start time
static ULONGLONG startTime = 0;


// Function declarations

// Windows calls this function whenever the window receives a message
LRESULT CALLBACK WindowProc(
    HWND hwnd,
    UINT uMsg,
    WPARAM wParam,
    LPARAM lParam
);

// Prints the keyboard event and elapsed time
static void print_key_event(UINT virtualKey, const char *eventType);

// Converts virtual-key code into a readable key name
static void get_key_name(UINT virtualKey, LPARAM lParam, char *keyName, int bufferSize);


// Convert virtual-key code into a readable key name
static void get_key_name(
    UINT virtualKey,
    LPARAM lParam,
    char *keyName,
    int bufferSize)
{
    LONG keyInformation;

    // Extract scan code and extended-key information from lParam
    keyInformation = (LONG)lParam;

    // GetKeyNameText expects the scan code and extended-key flag
    // in the format used by keyboard messages
    if (GetKeyNameTextA(
            keyInformation,     // Keyboard message information from lParam
            keyName,             // Buffer where the key name is stored
            bufferSize           // Maximum buffer size
        ) == 0)
    {
        // Fallback if Windows cannot retrieve the key name
        snprintf(keyName, bufferSize, "VK_%u", virtualKey);
    }
}


// Print keyboard event and elapsed time
static void print_key_event(UINT virtualKey, const char *eventType)
{
    char keyName[64];

    ULONGLONG currentTime;
    ULONGLONG elapsedTime;

    double elapsedSeconds;

    // Retrieve readable key name
    // A scan code is not available here, so use a fallback mapping
    if (virtualKey >= 'A' && virtualKey <= 'Z')
    {
        snprintf(keyName, sizeof(keyName), "%c", (char)virtualKey);
    }
    else if (virtualKey >= '0' && virtualKey <= '9')
    {
        snprintf(keyName, sizeof(keyName), "%c", (char)virtualKey);
    }
    else if (virtualKey == VK_ESCAPE)
    {
        snprintf(keyName, sizeof(keyName), "ESC");
    }
    else if (virtualKey == VK_RETURN)
    {
        snprintf(keyName, sizeof(keyName), "ENTER");
    }
    else if (virtualKey == VK_SPACE)
    {
        snprintf(keyName, sizeof(keyName), "SPACE");
    }
    else if (virtualKey == VK_TAB)
    {
        snprintf(keyName, sizeof(keyName), "TAB");
    }
    else
    {
        snprintf(keyName, sizeof(keyName), "VK_%u", virtualKey);
    }

    // Get current system tick count
    currentTime = GetTickCount64();

    // Calculate elapsed time from application start
    elapsedTime = currentTime - startTime;

    // Convert milliseconds into seconds
    elapsedSeconds = (double)elapsedTime / 1000.0;

    // Print event information
    printf("%-10s %-8s | Elapsed: %.3f seconds\n",
           keyName,
           eventType,
           elapsedSeconds);

    // Ensure output appears immediately
    fflush(stdout);
}


// Window procedure
LRESULT CALLBACK WindowProc(
    HWND hwnd,
    UINT uMsg,
    WPARAM wParam,
    LPARAM lParam)
{
    switch (uMsg)
    {
        case WM_KEYDOWN:
        {
            // Extract virtual-key code from wParam
            UINT virtualKey = (UINT)wParam;

            // Bit 30 indicates whether the key was already down
            // 0 = initial key press
            // 1 = repeated key press (auto-repeat)
            BOOL isAutoRepeat = (lParam & (1LL << 30)) != 0;

            if (isAutoRepeat)
            {
                print_key_event(virtualKey, "REPEAT");
            }
            else
            {
                print_key_event(virtualKey, "DOWN");
            }

            // Exit application when Escape is pressed
            if (virtualKey == VK_ESCAPE && !isAutoRepeat)
            {
                printf("\nEscape pressed. Closing application...\n");

                // Destroy the application window
                DestroyWindow(hwnd);
            }

            return 0;
        }

        case WM_KEYUP:
        {
            // Extract virtual-key code from wParam
            UINT virtualKey = (UINT)wParam;

            // Print key release event
            print_key_event(virtualKey, "UP");

            return 0;
        }

        case WM_DESTROY:
        {
            printf("\nWindow destroyed. Exiting message loop.\n");

            // Post WM_QUIT to terminate the message loop
            PostQuitMessage(0);

            return 0;
        }

        default:
        {
            // Let Windows perform default processing
            return DefWindowProc(
                hwnd,       // Handle of the window receiving the message
                uMsg,       // Message identifier
                wParam,     // Additional message information
                lParam      // Additional message information
            );
        }
    }
}


// Main function
int main(void)
{
    HINSTANCE hInstance;

    WNDCLASSEX wc = { 0 };

    HWND hwnd;

    MSG msg;

    BOOL messageResult;

    // Get the application instance handle
    hInstance = GetModuleHandle(NULL);

    if (hInstance == NULL)
    {
        fprintf(stderr, "Failed to retrieve application instance.\n");
        return EXIT_FAILURE;
    }

    // Initialize the window class structure

    wc.cbSize = sizeof(WNDCLASSEX);       // Size of this structure

    wc.style = CS_HREDRAW | CS_VREDRAW;   // Redraw window when width or height changes

    wc.lpfnWndProc = WindowProc;          // Function that handles window messages

    wc.cbClsExtra = 0;                    // No additional class memory

    wc.cbWndExtra = 0;                    // No additional window memory

    wc.hInstance = hInstance;             // Application instance handle

    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION); // Default application icon

    wc.hCursor = LoadCursor(NULL, IDC_ARROW);   // Default arrow cursor

    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); // Standard window background

    wc.lpszMenuName = NULL;               // No menu

    wc.lpszClassName = WINDOW_CLASS_NAME; // Registered window class name

    wc.hIconSm = LoadIcon(NULL, IDI_APPLICATION); // Small application icon


    // Register the window class
    if (RegisterClassEx(&wc) == 0)
    {
        fprintf(stderr, "Window class registration failed. Error: %lu\n",
                (unsigned long)GetLastError());

        return EXIT_FAILURE;
    }


    // Create the application window
    hwnd = CreateWindowEx(
        0,                          // No extended window style
        WINDOW_CLASS_NAME,          // Registered window class
        WINDOW_TITLE,               // Window title
        WS_OVERLAPPEDWINDOW,        // Standard overlapped window
        CW_USEDEFAULT,              // Let Windows choose X position
        CW_USEDEFAULT,              // Let Windows choose Y position
        600,                        // Window width
        400,                        // Window height
        NULL,                       // No parent window
        NULL,                       // No menu
        hInstance,                  // Application instance handle
        NULL                        // No additional creation data
    );

    if (hwnd == NULL)
    {
        fprintf(stderr, "Window creation failed. Error: %lu\n",
                (unsigned long)GetLastError());

        return EXIT_FAILURE;
    }


    // Initialize the monitoring start time
    startTime = GetTickCount64();

    printf("Raw Keyboard Event Visualizer Started\n");
    printf("-------------------------------------\n");
    printf("Click the application window and press keys.\n");
    printf("Press ESC to exit.\n\n");

    // Display the created window
    ShowWindow(
        hwnd,       // Handle of the window to display
        SW_SHOW     // Display the window normally
    );

    // Request an initial window update
    UpdateWindow(hwnd);


    // Start the Windows message loop
    while (1)
    {
        // Retrieve a message from the thread message queue
        messageResult = GetMessage(
            &msg,       // Address of MSG structure to receive the message
            NULL,       // Retrieve messages for all thread windows
            0,          // No minimum message filter
            0           // No maximum message filter
        );

        // Check for message retrieval error
        if (messageResult == -1)
        {
            fprintf(stderr, "GetMessage failed. Error: %lu\n",
                    (unsigned long)GetLastError());

            DestroyWindow(hwnd);

            return EXIT_FAILURE;
        }

        // WM_QUIT was retrieved; exit the message loop
        if (messageResult == 0)
        {
            break;
        }

        // Translate virtual-key messages into character messages
        TranslateMessage(&msg);

        // Dispatch message to the appropriate window procedure
        DispatchMessage(&msg);
    }


    printf("\nKeyboard monitoring completed.\n");

    return EXIT_SUCCESS;
}
