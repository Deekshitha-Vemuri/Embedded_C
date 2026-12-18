/*
    TASK 59: SERIAL PORT HOT-PLUG WATCHER

    Build command

    cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe /link Setupapi.lib User32.lib Advapi32.lib
*/

#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <dbt.h>
#include <setupapi.h>

#include <stdio.h>
#include <wchar.h>
#include <stddef.h>

#include "config.h"


/* ---------------------------------------------------------
   WINDOWS DEVICE CLASS IDENTIFIERS
   --------------------------------------------------------- */

/*
    GUID_DEVCLASS_PORTS:
    Identifies the Windows Ports device setup class.

    We use this GUID to enumerate currently present COM-port
    devices and retrieve their PortName registry values.
*/
static const GUID g_portsDeviceClassGuid =
{
    0x4D36E978,
    0xE325,
    0x11CE,
    { 0xBF, 0xC1, 0x08, 0x00, 0x2B, 0xE1, 0x03, 0x18 }
};

/*
    GUID_DEVINTERFACE_COMPORT:
    Identifies the COM-port device interface class.

    We use this GUID when registering for arrival and removal
    notifications.
*/
static const GUID g_comPortInterfaceGuid =
{
    0x86E0D1E0,
    0x8089,
    0x11D0,
    { 0x9C, 0xE4, 0x08, 0x00, 0x3E, 0x30, 0x1F, 0x73 }
};


/* ---------------------------------------------------------
   DATA STRUCTURES
   --------------------------------------------------------- */

/*
    Stores the COM ports detected at one particular moment.
*/
typedef struct
{
    WCHAR ports[MAX_COM_PORTS][MAX_COM_PORT_NAME_CHARS];
    DWORD count;

} ComPortSnapshot;


/*
    Stores the Windows handles and current application state.
*/
typedef struct
{
    HWND messageWindow;

    HDEVNOTIFY notificationHandle;

    ComPortSnapshot previousSnapshot;

    BOOL notificationRegistered;

    BOOL deviceChangePending;

} AppState;


/* ---------------------------------------------------------
   GLOBAL APPLICATION STATE
   --------------------------------------------------------- */

/*
    Our application uses one message-only window.

    The window procedure uses this pointer to access application state.
*/
static AppState* g_appState = NULL;

/*
    Windows thread ID of our main application thread.

    The console control handler uses this ID to post WM_QUIT
    to the correct thread.
*/
static DWORD g_mainThreadId = 0;


/* ---------------------------------------------------------
   FUNCTION DECLARATIONS
   --------------------------------------------------------- */

/*
    Handles Windows messages received by our message-only window.
*/
LRESULT CALLBACK WindowProcedure(
    HWND hwnd,          // Window that received the message.
    UINT message,       // Message identifier.
    WPARAM wParam,      // Additional message information.
    LPARAM lParam       // Additional message data.
);

/*
    Handles Ctrl+C and Ctrl+Break from the console.
*/
BOOL WINAPI ConsoleControlHandler(
    DWORD controlType   // Type of console control event.
);

/*
    Creates and registers our message-only window.
*/
BOOL CreateMessageWindow(
    AppState* appState,         // Stores the window handle.
    HINSTANCE instanceHandle   // Handle of our running executable.
);

/*
    Registers our window for COM-port device notifications.
*/
BOOL RegisterComPortNotifications(
    AppState* appState          // Stores the notification registration handle.
);

/*
    Reads all currently present COM port names into a snapshot.
*/
BOOL EnumerateComPorts(
    ComPortSnapshot* snapshot   // Receives the detected COM port names.
);

/*
    Adds one COM port name to a snapshot.
*/
BOOL AddPortToSnapshot(
    ComPortSnapshot* snapshot, // Snapshot that receives the port.
    const WCHAR* portName       // COM port name, such as COM5.
);

/*
    Checks whether a snapshot already contains a COM port.
*/
BOOL SnapshotContainsPort(
    const ComPortSnapshot* snapshot, // Snapshot to search.
    const WCHAR* portName             // COM port name to find.
);

/*
    Compares two snapshots and prints added and removed ports.
*/
void CompareSnapshots(
    const ComPortSnapshot* oldSnapshot, // Previously detected ports.
    const ComPortSnapshot* newSnapshot  // Newly detected ports.
);

/*
    Takes a new snapshot and reports actual changes.
*/
void RefreshAndReport(
    AppState* appState          // Application state containing the old snapshot.
);

/*
    Releases notification and window resources.
*/
void CleanupApplication(
    AppState* appState,         // Application resources to release.
    HINSTANCE instanceHandle,  // Application instance used to unregister the class.
    BOOL classRegistered        // Indicates whether the window class was registered.
);


/* ---------------------------------------------------------
   FUNCTION: SnapshotContainsPort
   --------------------------------------------------------- */

BOOL SnapshotContainsPort(
    const ComPortSnapshot* snapshot, // Snapshot to search.
    const WCHAR* portName             // COM port name to find.
)
{
    DWORD index;

    for (index = 0; index < snapshot->count; index++)
    {
        /*
            Compare without case sensitivity.

            COM5 and com5 should be treated as the same port.
        */
        if (_wcsicmp(snapshot->ports[index], portName) == 0)
        {
            return TRUE;
        }
    }

    return FALSE;
}


/* ---------------------------------------------------------
   FUNCTION: AddPortToSnapshot
   --------------------------------------------------------- */

BOOL AddPortToSnapshot(
    ComPortSnapshot* snapshot, // Snapshot that receives the port.
    const WCHAR* portName       // COM port name, such as COM5.
)
{
    size_t nameLength;

    /*
        Do not add the same COM port more than once.
    */
    if (SnapshotContainsPort(snapshot, portName))
    {
        return TRUE;
    }

    /*
        Check whether the snapshot has available space.
    */
    if (snapshot->count >= MAX_COM_PORTS)
    {
        wprintf(L"[WARNING] Maximum COM port capacity reached.\n");
        return FALSE;
    }

    /*
        Check whether the name fits in our configured buffer.
    */
    nameLength = wcslen(portName);

    if (nameLength >= MAX_COM_PORT_NAME_CHARS)
    {
        wprintf(L"[WARNING] COM port name is too long. Skipping it.\n");
        return FALSE;
    }

    /*
        Copy the COM port name into the next available position.
    */
    wcscpy_s(
        snapshot->ports[snapshot->count], // Destination buffer.
        MAX_COM_PORT_NAME_CHARS,          // Destination capacity in WCHAR elements.
        portName                          // Source COM port name.
    );

    snapshot->count++;

    return TRUE;
}


/* ---------------------------------------------------------
   FUNCTION: EnumerateComPorts
   --------------------------------------------------------- */

BOOL EnumerateComPorts(
    ComPortSnapshot* snapshot   // Receives the detected COM port names.
)
{
    HDEVINFO deviceInfoSet;

    SP_DEVINFO_DATA deviceInfoData;

    DWORD deviceIndex;

    DWORD enumError;

    BOOL enumerationSuccessful = TRUE;

    /*
        Start with an empty snapshot.
    */
    ZeroMemory(snapshot, sizeof(*snapshot));

    /*
        STEP 1:
        Get the list of currently present devices belonging
        to the Windows Ports device setup class.
    */
    deviceInfoSet = SetupDiGetClassDevsW(
        &g_portsDeviceClassGuid, // Ports device setup class GUID.
        NULL,                    // Do not restrict enumeration to one bus.
        NULL,                    // No parent window is required.
        DIGCF_PRESENT            // Include only devices currently present.
    );

    if (deviceInfoSet == INVALID_HANDLE_VALUE)
    {
        DWORD errorCode = GetLastError();

        wprintf(
            L"[ERROR] SetupDiGetClassDevsW failed. Error: %lu\n",
            errorCode
        );

        return FALSE;
    }

    /*
        STEP 2:
        Enumerate the devices one by one.
    */
    for (deviceIndex = 0; ; deviceIndex++)
    {
        /*
            Initialize the structure before passing it to Windows.
        */
        ZeroMemory(&deviceInfoData, sizeof(deviceInfoData));

        deviceInfoData.cbSize = sizeof(SP_DEVINFO_DATA);

        /*
            Retrieve the next device in the Ports device class.
        */
        if (!SetupDiEnumDeviceInfo(
            deviceInfoSet,  // Device information set.
            deviceIndex,    // Zero-based device index.
            &deviceInfoData // Receives information about this device.
        ))
        {
            enumError = GetLastError();

            /*
                ERROR_NO_MORE_ITEMS means enumeration is complete.
                It is a normal result, not an unexpected failure.
            */
            if (enumError == ERROR_NO_MORE_ITEMS)
            {
                break;
            }

            wprintf(
                L"[ERROR] SetupDiEnumDeviceInfo failed. Error: %lu\n",
                enumError
            );

            enumerationSuccessful = FALSE;
            break;
        }

        /*
            STEP 3:
            Open the device's global hardware registry key.

            We need this key to read the PortName value.
        */
        {
            HKEY deviceRegistryKey;

            deviceRegistryKey = SetupDiOpenDevRegKey(
                deviceInfoSet,          // Device information set.
                &deviceInfoData,        // Current device information.
                DICS_FLAG_GLOBAL,      // Open the global device configuration key.
                0,                      // Hardware profile is ignored for global scope.
                DIREG_DEV,              // Open the device hardware registry key.
                KEY_QUERY_VALUE         // Only read access is required.
            );

            /*
                Some devices in the Ports class may not have
                a readable PortName value. Skip those devices.
            */
            if (deviceRegistryKey == INVALID_HANDLE_VALUE)
            {
                continue;
            }

            /*
                STEP 4:
                Read the PortName registry value.
            */
            {
                WCHAR portName[MAX_COM_PORT_NAME_CHARS] = { 0 };

                DWORD valueType = 0;

                DWORD valueBytes = sizeof(portName);

                LSTATUS queryStatus;

                queryStatus = RegQueryValueExW(
                    deviceRegistryKey,       // Open device registry key.
                    L"PortName",             // Name of the COM port registry value.
                    NULL,                    // Reserved parameter; must be NULL.
                    &valueType,              // Receives the registry data type.
                    (LPBYTE)portName,        // Receives the COM port name.
                    &valueBytes              // Buffer size in bytes; receives actual size.
                );

                /*
                    PortName should be a REG_SZ string.
                    Check the type and returned buffer size.
                */
                if (queryStatus == ERROR_SUCCESS &&
                    valueType == REG_SZ &&
                    valueBytes >= sizeof(WCHAR) &&
                    valueBytes <= sizeof(portName) &&
                    valueBytes % sizeof(WCHAR) == 0)
                {
                    size_t returnedCharacters;

                    returnedCharacters = valueBytes / sizeof(WCHAR);

                    /*
                        If Windows did not include a null terminator,
                        add one if there is room in our buffer.
                    */
                    if (portName[returnedCharacters - 1] != L'\0')
                    {
                        if (returnedCharacters < MAX_COM_PORT_NAME_CHARS)
                        {
                            portName[returnedCharacters] = L'\0';
                        }
                        else
                        {
                            portName[0] = L'\0';
                        }
                    }

                    /*
                        Add only a non-empty COM port name.
                    */
                    if (portName[0] != L'\0')
                    {
                        if (!AddPortToSnapshot(snapshot, portName))
                        {
                            /*
                                The snapshot is full or the name
                                cannot be stored safely.
                            */
                        }
                    }
                }
                else if (queryStatus != ERROR_SUCCESS &&
                         queryStatus != ERROR_FILE_NOT_FOUND)
                {
                    /*
                        RegQueryValueExW returns its error code directly.
                        We do not use GetLastError() for this API.
                    */
                }
            }

            /*
                STEP 5:
                Close the registry key after reading PortName.
            */
            if (RegCloseKey(
                deviceRegistryKey // Registry key handle to close.
            ) != ERROR_SUCCESS)
            {
                wprintf(L"[WARNING] RegCloseKey reported an error.\n");
            }
        }
    }

    /*
        STEP 6:
        Release the device information set.
    */
    if (!SetupDiDestroyDeviceInfoList(
        deviceInfoSet // Device information set to release.
    ))
    {
        DWORD errorCode = GetLastError();

        wprintf(
            L"[WARNING] SetupDiDestroyDeviceInfoList failed. Error: %lu\n",
            errorCode
        );
    }

    return enumerationSuccessful;
}


/* ---------------------------------------------------------
   FUNCTION: CompareSnapshots
   --------------------------------------------------------- */

void CompareSnapshots(
    const ComPortSnapshot* oldSnapshot, // Previously detected ports.
    const ComPortSnapshot* newSnapshot  // Newly detected ports.
)
{
    DWORD index;

    /*
        Check which old ports are missing from the new snapshot.
        These ports have been removed.
    */
    for (index = 0; index < oldSnapshot->count; index++)
    {
        if (!SnapshotContainsPort(
            newSnapshot,                 // Search the new snapshot.
            oldSnapshot->ports[index]   // Look for this old COM port.
        ))
        {
            wprintf(
                L"[DEVICE] %ls removed\n",
                oldSnapshot->ports[index]
            );
        }
    }

    /*
        Check which new ports were not present in the old snapshot.
        These ports have been added.
    */
    for (index = 0; index < newSnapshot->count; index++)
    {
        if (!SnapshotContainsPort(
            oldSnapshot,                // Search the old snapshot.
            newSnapshot->ports[index]  // Look for this new COM port.
        ))
        {
            wprintf(
                L"[DEVICE] %ls added\n",
                newSnapshot->ports[index]
            );
        }
    }
}


/* ---------------------------------------------------------
   FUNCTION: RefreshAndReport
   --------------------------------------------------------- */

void RefreshAndReport(
    AppState* appState          // Application state containing the old snapshot.
)
{
    ComPortSnapshot currentSnapshot;

    /*
        Read the COM ports currently available in Windows.
    */
    if (!EnumerateComPorts(&currentSnapshot))
    {
        wprintf(
            L"[WARNING] Could not refresh the COM port snapshot.\n"
        );

        /*
            Keep the previous snapshot.
            We should not replace it with incomplete data.
        */
        return;
    }

    /*
        Compare the previous and current COM port lists.
    */
    CompareSnapshots(
        &appState->previousSnapshot, // Previously detected COM ports.
        &currentSnapshot             // Newly detected COM ports.
    );

    /*
        Save the new snapshot for the next comparison.
    */
    appState->previousSnapshot = currentSnapshot;
}


/* ---------------------------------------------------------
   FUNCTION: WindowProcedure
   --------------------------------------------------------- */
LRESULT CALLBACK WindowProcedure(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_DEVICECHANGE)
    {
        if ((wParam == DBT_DEVICEARRIVAL || wParam == DBT_DEVICEREMOVECOMPLETE) &&
            lParam != 0)
        {
            PDEV_BROADCAST_HDR header = (PDEV_BROADCAST_HDR)lParam;

            if (header->dbch_devicetype == DBT_DEVTYP_DEVICEINTERFACE &&
                header->dbch_size >= offsetof(DEV_BROADCAST_DEVICEINTERFACE_W, dbcc_name))
            {
                PDEV_BROADCAST_DEVICEINTERFACE_W itf =
                    (PDEV_BROADCAST_DEVICEINTERFACE_W)lParam;

                if (IsEqualGUID(&itf->dbcc_classguid, &g_comPortInterfaceGuid))
                {
                    /* Restarts the timer if it is already running (debounce). */
                    SetTimer(hwnd, REFRESH_TIMER_ID, REFRESH_DELAY_MS, NULL);
                    return TRUE;
                }
            }
        }
        return TRUE;
    }

    if (message == WM_TIMER && wParam == REFRESH_TIMER_ID)
    {
        KillTimer(hwnd, REFRESH_TIMER_ID);

        if (g_appState != NULL)
        {
            RefreshAndReport(g_appState);
        }
        return 0;
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}


/* ---------------------------------------------------------
   FUNCTION: CreateMessageWindow
   --------------------------------------------------------- */

BOOL CreateMessageWindow(
    AppState* appState,         // Stores the window handle.
    HINSTANCE instanceHandle   // Handle of our running executable.
)
{
    WNDCLASSEXW windowClass;

    ATOM classAtom;

    /*
        Prepare the window class information.
    */
    ZeroMemory(&windowClass, sizeof(windowClass));

    windowClass.cbSize = sizeof(WNDCLASSEXW);

    windowClass.lpfnWndProc = WindowProcedure;

    windowClass.hInstance = instanceHandle;

    windowClass.lpszClassName = WINDOW_CLASS_NAME;

    /*
        Register the window class with Windows.
    */
    classAtom = RegisterClassExW(
        &windowClass // Pointer to the initialized window class.
    );

    if (classAtom == 0)
    {
        DWORD errorCode = GetLastError();

        wprintf(
            L"[ERROR] RegisterClassExW failed. Error: %lu\n",
            errorCode
        );

        return FALSE;
    }

    /*
        Create an invisible message-only window.

        HWND_MESSAGE makes this a message-only window.
        It does not appear on the desktop.
    */
    appState->messageWindow = CreateWindowExW(
        0,                      // No extended window styles are needed.
        WINDOW_CLASS_NAME,      // Name of our registered window class.
        L"",                    // No visible window title is needed.
        0,                      // No visible window styles are needed.
        0,                      // No screen X position is needed.
        0,                      // No screen Y position is needed.
        0,                      // No visible window width is needed.
        0,                      // No visible window height is needed.
        HWND_MESSAGE,           // Create a message-only window.
        NULL,                   // No menu or child-window identifier is needed.
        instanceHandle,         // Handle of our running executable.
        NULL                    // No additional creation data is needed.
    );

    if (appState->messageWindow == NULL)
    {
        DWORD errorCode = GetLastError();

        wprintf(
            L"[ERROR] CreateWindowExW failed. Error: %lu\n",
            errorCode
        );

        return FALSE;
    }

    return TRUE;
}


/* ---------------------------------------------------------
   FUNCTION: RegisterComPortNotifications
   --------------------------------------------------------- */

BOOL RegisterComPortNotifications(
    AppState* appState          // Stores the notification registration handle.
)
{
    DEV_BROADCAST_DEVICEINTERFACE_W notificationFilter;

    /*
        Prepare the notification filter.
    */
    ZeroMemory(&notificationFilter, sizeof(notificationFilter));

    notificationFilter.dbcc_size =
        sizeof(DEV_BROADCAST_DEVICEINTERFACE_W);

    notificationFilter.dbcc_devicetype =
        DBT_DEVTYP_DEVICEINTERFACE;

    notificationFilter.dbcc_reserved = 0;

    notificationFilter.dbcc_classguid =
        g_comPortInterfaceGuid;

    /*
        Ask Windows to notify our message-only window
        about COM-port device-interface changes.
    */
    appState->notificationHandle = RegisterDeviceNotificationW(
        appState->messageWindow,     // Window that should receive notifications.
        &notificationFilter,         // Filter describing COM-port interfaces.
        DEVICE_NOTIFY_WINDOW_HANDLE  // Recipient is a window handle.
    );

    if (appState->notificationHandle == NULL)
    {
        DWORD errorCode = GetLastError();

        wprintf(
            L"[ERROR] RegisterDeviceNotificationW failed. Error: %lu\n",
            errorCode
        );

        return FALSE;
    }

    appState->notificationRegistered = TRUE;

wprintf(L"[DEBUG] COM port notification registration successful.\n");

return TRUE;
}


/* ---------------------------------------------------------
   FUNCTION: ConsoleControlHandler
   --------------------------------------------------------- */

BOOL WINAPI ConsoleControlHandler(
    DWORD controlType   // Type of console control event.
)
{
    /*
        Handle Ctrl+C and Ctrl+Break.

        PostThreadMessageW sends WM_QUIT to our main thread.
        This allows GetMessageW to return and the program
        to perform its cleanup.
    */
    if (controlType == CTRL_C_EVENT ||
        controlType == CTRL_BREAK_EVENT)
    {
        PostThreadMessageW(
            g_mainThreadId, // Main application thread ID.
            WM_QUIT,        // Message that stops the message loop.
            0,              // No additional information is required.
            0               // No additional information is required.
        );

        return TRUE;
    }

    /*
        Let Windows handle other console control events.
    */
    return FALSE;
}


/* ---------------------------------------------------------
   FUNCTION: CleanupApplication
   --------------------------------------------------------- */

void CleanupApplication(
    AppState* appState,         // Application resources to release.
    HINSTANCE instanceHandle,  // Application instance used to unregister the class.
    BOOL classRegistered        // Indicates whether the window class was registered.
)
{
    /*
        STEP 1:
        Stop receiving device notifications.
    */
    if (appState->notificationRegistered)
    {
        if (!UnregisterDeviceNotification(
            appState->notificationHandle // Notification registration handle.
        ))
        {
            DWORD errorCode = GetLastError();

            wprintf(
                L"[WARNING] UnregisterDeviceNotification failed. Error: %lu\n",
                errorCode
            );
        }

        appState->notificationRegistered = FALSE;

        appState->notificationHandle = NULL;
    }

    /*
        STEP 2:
        Destroy the message-only window.
    */
    if (appState->messageWindow != NULL)
    {
        if (!DestroyWindow(
            appState->messageWindow // Window handle to destroy.
        ))
        {
            DWORD errorCode = GetLastError();

            wprintf(
                L"[WARNING] DestroyWindow failed. Error: %lu\n",
                errorCode
            );
        }

        appState->messageWindow = NULL;
    }

    /*
        STEP 3:
        Unregister the window class.
    */
    if (classRegistered)
    {
        if (!UnregisterClassW(
            WINDOW_CLASS_NAME, // Name of the registered window class.
            instanceHandle     // Application instance that registered it.
        ))
        {
            DWORD errorCode = GetLastError();

            wprintf(
                L"[WARNING] UnregisterClassW failed. Error: %lu\n",
                errorCode
            );
        }
    }

    /*
        The global pointer is no longer needed.
    */
    g_appState = NULL;
}


/* ---------------------------------------------------------
   FUNCTION: main
   --------------------------------------------------------- */

int main(void)
{
    AppState appState;

    HINSTANCE instanceHandle;

    BOOL classRegistered = FALSE;

    BOOL consoleHandlerRegistered = FALSE;

    MSG message;

    int messageResult;

    /*
        Initialize application state.
    */
    ZeroMemory(&appState, sizeof(appState));

    g_appState = &appState;

    g_mainThreadId = GetCurrentThreadId();

    wprintf(L"\n========================================\n");
    wprintf(L"       %ls\n", APP_TITLE);
    wprintf(L"========================================\n\n");

    /*
        STEP 1:
        Get the module handle of our running executable.
    */
    instanceHandle = GetModuleHandleW(
        NULL // NULL requests the current executable's module handle.
    );

    if (instanceHandle == NULL)
    {
        DWORD errorCode = GetLastError();

        wprintf(
            L"[ERROR] GetModuleHandleW failed. Error: %lu\n",
            errorCode
        );

        g_appState = NULL;

        return 1;
    }

    /*
        STEP 2:
        Create the message-only window.
    */
    if (!CreateMessageWindow(
        &appState,       // Stores the created window handle.
        instanceHandle   // Handle of our running executable.
    ))
    {
        CleanupApplication(
            &appState,          // Release any resources already created.
            instanceHandle,     // Application instance.
            classRegistered     // Window class was not registered successfully.
        );

        return 1;
    }

    classRegistered = TRUE;

    /*
        STEP 3:
        Register for COM-port device notifications.
    */
    if (!RegisterComPortNotifications(
        &appState // Stores the notification registration handle.
    ))
    {
        CleanupApplication(
            &appState,          // Release application resources.
            instanceHandle,     // Application instance.
            classRegistered     // Window class was registered.
        );

        return 1;
    }

    /*
        STEP 4:
        Take the initial COM port snapshot.

        Register notifications before enumeration so that
        changes occurring during startup can be processed later.
    */
    if (!EnumerateComPorts(
        &appState.previousSnapshot // Receives the initial COM port list.
    ))
    {
        wprintf(L"[ERROR] Initial COM port enumeration failed.\n");

        CleanupApplication(
            &appState,          // Release application resources.
            instanceHandle,     // Application instance.
            classRegistered     // Window class was registered.
        );

        return 1;
    }

    /*
        Print all COM ports detected at startup.
    */
    wprintf(
        L"Initial COM ports (%lu):\n",
        appState.previousSnapshot.count
    );

    if (appState.previousSnapshot.count == 0)
    {
        wprintf(L" No COM ports detected.\n");
    }

    {
        DWORD index;

        for (index = 0;
             index < appState.previousSnapshot.count;
             index++)
        {
            wprintf(
                L" %ls\n",
                appState.previousSnapshot.ports[index]
            );
        }
    }

    /*
        STEP 5:
        Make sure the main thread has a message queue before
        installing the console control handler.
    */
    PeekMessageW(
        &message,  // Receives any available message.
        NULL,      // Check the current thread's message queue.
        0,         // Do not filter the minimum message value.
        0,         // Do not filter the maximum message value.
        PM_NOREMOVE // Leave any retrieved message in the queue.
    );

    /*
        Register our Ctrl+C handler.
    */
    if (SetConsoleCtrlHandler(
        ConsoleControlHandler, // Function that handles Ctrl+C and Ctrl+Break.
        TRUE                   // Register this handler.
    ))
    {
        consoleHandlerRegistered = TRUE;
    }
    else
    {
        wprintf(
            L"[WARNING] Could not register the console control handler.\n"
        );
    }

    wprintf(L"\nWatching for serial COM port changes...\n");
    wprintf(L"Press Ctrl+C to stop.\n\n");

    /*
        STEP 6:
        Main Windows message loop.

        GetMessageW waits until a message is available.
    */
    while (1)
    {
        messageResult = GetMessageW(
            &message, // Receives the next message.
            NULL,     // Retrieve messages for all windows on this thread.
            0,        // No minimum message filter.
            0         // No maximum message filter.
        );

        /*
            A return value of -1 means an error occurred.
        */
        if (messageResult == -1)
        {
            DWORD errorCode = GetLastError();

            wprintf(
                L"[ERROR] GetMessageW failed. Error: %lu\n",
                errorCode
            );

            break;
        }

        /*
            A return value of zero means WM_QUIT was received.
        */
        if (messageResult == 0)
        {
            break;
        }

        /*
            Translate the retrieved message when applicable.
        */
        TranslateMessage(
            &message // Message retrieved by GetMessageW.
        );

        /*
            Send the message to our window procedure.
        */
        DispatchMessageW(
            &message // Message to deliver to the window procedure.
        );

        /*
            STEP 7:
            Refresh the COM port list if a relevant notification
            was received by the window procedure.
        */
        if (appState.deviceChangePending)
        {
            /*
                Clear the flag before refreshing.

                The window procedure will set it again if another
                notification is processed later.
            */
            appState.deviceChangePending = FALSE;

            RefreshAndReport(
                &appState // Contains the previous COM port snapshot.
            );
        }
    }

    /*
        STEP 8:
        Remove the console control handler.
    */
    if (consoleHandlerRegistered)
    {
        SetConsoleCtrlHandler(
            ConsoleControlHandler, // Handler function to unregister.
            FALSE                  // FALSE removes the handler.
        );
    }

    /*
        STEP 9:
        Release Windows resources.
    */
    wprintf(L"\nStopping COM port watcher...\n");

    CleanupApplication(
        &appState,          // Application resources to release.
        instanceHandle,     // Application instance.
        classRegistered     // Indicates whether the class was registered.
    );

    wprintf(L"Cleanup completed.\n");

    return 0;
}
