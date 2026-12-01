/*
    Task 41: Game Controller Button Monitor

    Build command (MSVC Developer Command Prompt):

    cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe

    Xinput.lib is linked through the pragma below.

    Run:main.exe 0 10

    Arguments:
    argv[1] = XInput controller index (0 to 3)
    argv[2] = Monitoring duration in seconds

    Note:
    A compatible XInput controller is required to test actual
    button presses and joystick movements.
*/

// Required headers
#include <stdio.h>      // printf(), fprintf()
#include <stdlib.h>     // strtoull(), strtoul(), EXIT_FAILURE
#include <windows.h>    // GetTickCount64(), Sleep(), Windows data types
#include <Xinput.h>     // XInput API and controller structures
#include <errno.h>      // errno, ERANGE
#include <limits.h>     // ULLONG_MAX

#pragma comment(lib, "Xinput.lib") // Link the XInput library

// Polling interval in milliseconds
#define POLLING_INTERVAL_MS 50

// Structure to associate each button bitmask with its name
typedef struct
{
    WORD mask;
    const char *name;
} ButtonInfo;


// All buttons supported by XInput
static const ButtonInfo buttons[] =
{
    { XINPUT_GAMEPAD_A,              "A" },
    { XINPUT_GAMEPAD_B,              "B" },
    { XINPUT_GAMEPAD_X,              "X" },
    { XINPUT_GAMEPAD_Y,              "Y" },
    { XINPUT_GAMEPAD_START,          "START" },
    { XINPUT_GAMEPAD_BACK,           "BACK" },
    { XINPUT_GAMEPAD_DPAD_UP,        "DPAD_UP" },
    { XINPUT_GAMEPAD_DPAD_DOWN,      "DPAD_DOWN" },
    { XINPUT_GAMEPAD_DPAD_LEFT,      "DPAD_LEFT" },
    { XINPUT_GAMEPAD_DPAD_RIGHT,     "DPAD_RIGHT" },
    { XINPUT_GAMEPAD_LEFT_SHOULDER,  "LEFT_SHOULDER" },
    { XINPUT_GAMEPAD_RIGHT_SHOULDER, "RIGHT_SHOULDER" },
    { XINPUT_GAMEPAD_LEFT_THUMB,     "LEFT_THUMB" },
    { XINPUT_GAMEPAD_RIGHT_THUMB,    "RIGHT_THUMB" }
};


// Print initial controller state
static void print_initial_state(const XINPUT_GAMEPAD *gamepad)
{
    size_t i;

    printf("\nInitial controller state:\n");

    // Check every button using its bitmask
    for (i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++)
    {
        // Bitwise AND checks whether this button is pressed
        printf("%s = %d\n",
               buttons[i].name,
               (gamepad->wButtons & buttons[i].mask) != 0);
    }

    // Display trigger values
    printf("Left Trigger  = %u\n", (unsigned int)gamepad->bLeftTrigger);
    printf("Right Trigger = %u\n", (unsigned int)gamepad->bRightTrigger);

    // Display joystick axis values
    printf("Left Stick  : LX = %d, LY = %d\n",
           (int)gamepad->sThumbLX,
           (int)gamepad->sThumbLY);

    printf("Right Stick : RX = %d, RY = %d\n",
           (int)gamepad->sThumbRX,
           (int)gamepad->sThumbRY);
}


// Detect and print individual button changes
static void print_button_changes(WORD previousButtons, WORD currentButtons)
{
    size_t i;

    for (i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++)
    {
        // Extract the previous state of this button
        BOOL wasPressed =
            (previousButtons & buttons[i].mask) != 0;

        // Extract the current state of this button
        BOOL isPressed =
            (currentButtons & buttons[i].mask) != 0;

        // Print only when the button state changes
        if (wasPressed != isPressed)
        {
            printf("%s %s\n",
                   buttons[i].name,
                   isPressed ? "PRESSED" : "RELEASED");
        }
    }
}


// Compare and print changed trigger and joystick values
static void print_analog_changes(
    const XINPUT_GAMEPAD *previous,
    const XINPUT_GAMEPAD *current)
{
    if (previous->bLeftTrigger != current->bLeftTrigger)
    {
        printf("Left Trigger = %u\n",
               (unsigned int)current->bLeftTrigger);
    }

    if (previous->bRightTrigger != current->bRightTrigger)
    {
        printf("Right Trigger = %u\n",
               (unsigned int)current->bRightTrigger);
    }

    if (previous->sThumbLX != current->sThumbLX)
    {
        printf("LX = %d\n", (int)current->sThumbLX);
    }

    if (previous->sThumbLY != current->sThumbLY)
    {
        printf("LY = %d\n", (int)current->sThumbLY);
    }

    if (previous->sThumbRX != current->sThumbRX)
    {
        printf("RX = %d\n", (int)current->sThumbRX);
    }

    if (previous->sThumbRY != current->sThumbRY)
    {
        printf("RY = %d\n", (int)current->sThumbRY);
    }
}


// Main function
int main(int argc, char *argv[])
{
    unsigned long controllerIndex;
    unsigned long long durationSeconds;
    unsigned long long durationMs;

    char *endPointer;

    XINPUT_STATE currentState;
    XINPUT_STATE previousState;

    DWORD result;

    ULONGLONG startTime;
    ULONGLONG elapsedTime;

    BOOL wasConnected = FALSE;
    BOOL initialDisconnectReported = FALSE;

    DWORD previousError = ERROR_SUCCESS;

    // Validate the number of command-line arguments
    if (argc != 3)
    {
        fprintf(stderr, "Usage: %s <controller_index> <duration_seconds>\n",
                argv[0]);

        return EXIT_FAILURE;
    }

    // Reject negative controller indexes
    if (argv[1][0] == '-')
    {
        fprintf(stderr, "Invalid controller index.\n");
        return EXIT_FAILURE;
    }

    // Convert controller index from string to unsigned long
    errno = 0;

    controllerIndex = strtoul(argv[1], &endPointer, 10);

    // Validate controller index conversion
    if (errno == ERANGE || endPointer == argv[1] || *endPointer != '\0')
    {
        fprintf(stderr, "Invalid controller index.\n");
        return EXIT_FAILURE;
    }

    // Validate that the index is within the supported XInput slots
    if (controllerIndex >= XUSER_MAX_COUNT)
    {
        fprintf(stderr, "Controller index must be between 0 and 3.\n");
        return EXIT_FAILURE;
    }

    // Reject negative monitoring duration
    if (argv[2][0] == '-')
    {
        fprintf(stderr, "Invalid monitoring duration.\n");
        return EXIT_FAILURE;
    }

    // Convert duration from string to unsigned long long
    errno = 0;

    durationSeconds = strtoull(argv[2], &endPointer, 10);

    // Validate duration conversion
    if (errno == ERANGE || endPointer == argv[2] || *endPointer != '\0')
    {
        fprintf(stderr, "Invalid monitoring duration.\n");
        return EXIT_FAILURE;
    }

    // Duration must be greater than zero
    if (durationSeconds == 0)
    {
        fprintf(stderr, "Duration must be greater than zero.\n");
        return EXIT_FAILURE;
    }

    // Check whether converting seconds to milliseconds would overflow
    if (durationSeconds > ULLONG_MAX / 1000ULL)
    {
        fprintf(stderr, "Monitoring duration is too large.\n");
        return EXIT_FAILURE;
    }

    // Convert monitoring duration into milliseconds
    durationMs = durationSeconds * 1000ULL;

    printf("Game Controller Button Monitor\n");
    printf("Controller Index : %lu\n", controllerIndex);
    printf("Monitoring Time  : %llu seconds\n", durationSeconds);

    printf("\nStarting controller monitoring...\n");

    // Record the starting time in milliseconds
    startTime = GetTickCount64();

    // Continue polling until the requested duration expires
    while (1)
    {
        // Calculate elapsed time since monitoring started
        elapsedTime = GetTickCount64() - startTime;

        // Stop when the requested duration has elapsed
        if (elapsedTime >= durationMs)
        {
            break;
        }

        // Clear current state before retrieving new controller data
        ZeroMemory(&currentState, sizeof(currentState));

        // Retrieve the current state of the selected controller
        result = XInputGetState(
            (DWORD)controllerIndex, // Select the XInput controller slot
            &currentState           // Address where Windows writes controller state
        );

        // Check whether the controller is connected
        if (result == ERROR_SUCCESS)
        {
            // Detect a new connection
            if (!wasConnected)
            {
                printf("\nController %lu connected.\n", controllerIndex);

                // Display the initial controller state
                print_initial_state(&currentState.Gamepad);

                wasConnected = TRUE;
            }
            else
            {
                // Detect button changes
                print_button_changes(
                    previousState.Gamepad.wButtons,
                    currentState.Gamepad.wButtons
                );

                // Detect trigger and joystick changes
                print_analog_changes(
                    &previousState.Gamepad,
                    &currentState.Gamepad
                );
            }

            // Save current state for the next comparison
            previousState = currentState;

            // Reset the previous error after successful retrieval
            previousError = ERROR_SUCCESS;
        }
        else if (result == ERROR_DEVICE_NOT_CONNECTED)
        {
            // Print disconnection only once per connection transition
            if (wasConnected || !initialDisconnectReported)
            {
                printf("\nController %lu is not connected.\n",
                       controllerIndex);

                initialDisconnectReported = TRUE;
            }

            // Update connection status
            wasConnected = FALSE;
        }
        else
        {
            // Report a new unexpected error only once until it changes
            if (result != previousError)
            {
                fprintf(stderr, "\nXInput error: %lu\n", (unsigned long)result);

                previousError = result;
            }
        }

        // Pause briefly before the next polling attempt
        Sleep(POLLING_INTERVAL_MS);
    }

    printf("\nMonitoring completed.\n");

    return EXIT_SUCCESS;
}
