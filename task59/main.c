
/*
===============================================================================
PROJECT: Serial Port Hot-Plug Watcher
LANGUAGE: C17
PLATFORM: Windows 10 / Windows 11
COMPILER: MSVC

BUILD COMMAND:
cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe /link User32.lib Setupapi.lib Advapi32.lib
===============================================================================
*/

/*=============================================================================
  1. HEADER FILES
=============================================================================*/

#include <windows.h>
#include <dbt.h>
#include <setupapi.h>

#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <stddef.h>

#include "config.h"


/*=============================================================================
  2. SERIAL DEVICE INTERFACE GUID
=============================================================================*/

/*
    GUID_DEVINTERFACE_COMPORT

    Identifies the device interface category for serial COM ports.

    GUID:
    {86E0D1E0-8089-11D0-9CE4-08003E301F73}

    We define it locally so that no external GUID library is required.
*/
static const GUID SERIAL_PORT_INTERFACE_GUID =
{
    0x86E0D1E0,
    0x8089,
    0x11D0,
    { 0x9C, 0xE4, 0x08, 0x00, 0x3E, 0x30, 0x1F, 0x73 }
};


/*=============================================================================
  3. APPLICATION DATA STRUCTURES
=============================================================================*/

/*
    Stores the COM port names discovered during one enumeration.

    names:
        Fixed-size array containing COM port names.

    count:
        Number of valid COM port names currently stored.
*/
typedef struct
{
    WCHAR names[MAX_COM_PORTS][MAX_COM_PORT_NAME_CHARS];

    size_t count;

} ComPortSnapshot;


/*
    Stores the overall application state.

    messageWindow:
        Handle of our message-only window.

    notificationHandle:
        Handle returned by RegisterDeviceNotificationW().

    previousSnapshot:
        Previously discovered COM port list.

    notificationRegistered:
        Indicates whether device notification registration succeeded.

    deviceChangePending:
        Indicates that the COM port snapshot needs refreshing.
*/
typedef struct
{
    HWND messageWindow;

    HDEVNOTIFY notificationHandle;

    ComPortSnapshot previousSnapshot;

    BOOL notificationRegistered;

    BOOL deviceChangePending;

} AppState;


/*=============================================================================
  4. GLOBAL APPLICATION STATE
=============================================================================*/

/* All fields are initially initialized to zero. */
static AppState g_appState = { 0 };

/* Application instance handle. */
static HINSTANCE g_instance = NULL;

/* Main thread ID, used for Ctrl+C shutdown. */
static DWORD g_mainThreadId = 0;


/*=============================================================================
  5. FUNCTION DECLARATIONS
=============================================================================*/

/*
    Purpose:
        Handles messages delivered to our message-only window.

    hwnd:
        Handle of the window receiving the message.

    message:
        Identifier of the received Windows message.

    wParam:
        Additional information associated with the message.

    lParam:
        Additional information or a pointer to message data.

    Returns:
        An appropriate Windows message-processing result.
*/
static LRESULT CALLBACK windowProcedure(
    HWND hwnd,
    UINT message,
    WPARAM wParam,
    LPARAM lParam
);


/*
    Purpose:
        Registers the window class.

    Parameters:
        None.

    Returns:
        TRUE if registration succeeds.
        FALSE if registration fails.
*/
static BOOL registerWindowClass(void);


/*
    Purpose:
        Creates the invisible message-only window.

    Parameters:
        None.

    Returns:
        TRUE if creation succeeds.
        FALSE if creation fails.
*/
static BOOL createMessageWindow(void);


/*
    Purpose:
        Registers the application for serial device notifications.

    Parameters:
        None.

    Returns:
        TRUE if registration succeeds.
        FALSE if registration fails.
*/
static BOOL registerSerialNotifications(void);


/*
    Purpose:
        Checks whether a COM port name already exists in a snapshot.

    snapshot:
        Pointer to the snapshot being searched.

    portName:
        COM port name to search for.

    Returns:
        TRUE if the name exists.
        FALSE otherwise.
*/
static BOOL snapshotContainsPort(
    const ComPortSnapshot *snapshot,
    const WCHAR *portName
);


/*
    Purpose:
        Retrieves and validates one device's COM port name.

    deviceInfoSet:
        Device information set containing the device.

    deviceInfoData:
        Structure identifying the device instance.

    portName:
        Destination buffer for the COM port name.

    bufferCapacity:
        Number of WCHAR elements available in the destination buffer.

    Returns:
        TRUE if a valid COM port name is retrieved.
        FALSE if retrieval or validation fails.
*/
static BOOL getComPortName(
    HDEVINFO deviceInfoSet,
    SP_DEVINFO_DATA *deviceInfoData,
    WCHAR *portName,
    size_t bufferCapacity
);


/*
    Purpose:
        Enumerates all currently present serial COM ports.

    snapshot:
        Destination structure receiving the discovered COM port names.

    Returns:
        TRUE if enumeration completes successfully.
        FALSE if enumeration fails.
*/
static BOOL enumerateComPorts(ComPortSnapshot *snapshot);


/*
    Purpose:
        Compares two COM port snapshots.

    previous:
        Previously stored COM port snapshot.

    current:
        Newly enumerated COM port snapshot.

    Returns:
        No value. Prints added and removed COM ports.
*/
static void compareSnapshots(
    const ComPortSnapshot *previous,
    const ComPortSnapshot *current
);


/*
    Purpose:
        Refreshes the COM port list and compares it with the previous list.

    Parameters:
        None.

    Returns:
        TRUE if enumeration and comparison succeed.
        FALSE if enumeration fails.
*/
static BOOL refreshComPortSnapshot(void);


/*
    Purpose:
        Processes Windows messages received by the message-only window.

    hwnd:
        Handle of the window receiving the message.

    message:
        Windows message identifier.

    wParam:
        Additional message information.

    lParam:
        Additional message information or pointer to message data.

    Returns:
        Appropriate Windows message-processing result.
*/
static LRESULT CALLBACK windowProcedure(
    HWND hwnd,
    UINT message,
    WPARAM wParam,
    LPARAM lParam
);


/*
    Purpose:
        Runs the Windows message loop.

    Parameters:
        None.

    Returns:
        TRUE when the message loop exits normally.
        FALSE if message retrieval fails.
*/
static BOOL runMessageLoop(void);


/*
    Purpose:
        Handles console shutdown events such as Ctrl+C.

    controlType:
        Identifies the console control event.

    Returns:
        TRUE if the event is handled.
        FALSE otherwise.
*/
static BOOL WINAPI consoleControlHandler(DWORD controlType);


/*
    Purpose:
        Releases registered notifications and window resources.

    classRegistered:
        Indicates whether the window class was successfully registered.

    consoleHandlerRegistered:
        Indicates whether the console control handler was registered.

    Parameters:
        No return value.
*/
static void cleanupWatcher(
    BOOL classRegistered,
    BOOL consoleHandlerRegistered
);


/*=============================================================================
  6. WINDOW CLASS REGISTRATION
=============================================================================*/

/*
    Purpose:
        Registers the window class used by our message-only window.

    Parameters:
        None.

    Returns:
        TRUE if registration succeeds.
        FALSE if registration fails.
*/
static BOOL registerWindowClass(void)
{
    WNDCLASSEXW windowClass = { 0 };

    /* Set the required structure size. */
    windowClass.cbSize = sizeof(WNDCLASSEXW);

    /* Function that will process messages received by this window. */
    windowClass.lpfnWndProc = windowProcedure;

    /* Application instance handle. */
    windowClass.hInstance = g_instance;

    /* Name of our registered window class. */
    windowClass.lpszClassName = WINDOW_CLASS_NAME;

    /* Register the window class with Windows. */
    if (RegisterClassExW(
        &windowClass              /* lpwcx: Pointer to the window class structure. */
    ) == 0)
    {
        DWORD error = GetLastError();

        fwprintf(
            stderr,
            L"RegisterClassExW failed. Error: %lu\n",
            error
        );

        return FALSE;
    }

    return TRUE;
}


/*=============================================================================
  7. MESSAGE-ONLY WINDOW CREATION
=============================================================================*/

/*
    Purpose:
        Creates the invisible message-only window.

    Parameters:
        None.

    Returns:
        TRUE if creation succeeds.
        FALSE if creation fails.
*/
static BOOL createMessageWindow(void)
{
    g_appState.messageWindow = CreateWindowExW(
        0,                  /* dwExStyle: No extended window styles. */

        WINDOW_CLASS_NAME,  /* lpClassName: Previously registered window class. */

        APP_TITLE,          /* lpWindowName: Window name. */

        0,                  /* dwStyle: No visible-window style is required. */

        0,                  /* X: Screen position is not needed. */
        0,                  /* Y: Screen position is not needed. */

        0,                  /* nWidth: No visible width is needed. */
        0,                  /* nHeight: No visible height is needed. */

        HWND_MESSAGE,       /* hWndParent: Creates a message-only window. */

        NULL,               /* hMenu: No menu. */

        g_instance,         /* hInstance: Application instance handle. */

        NULL                /* lpParam: No additional creation data. */
    );

    if (g_appState.messageWindow == NULL)
    {
        DWORD error = GetLastError();

        fwprintf(
            stderr,
            L"CreateWindowExW failed. Error: %lu\n",
            error
        );

        return FALSE;
    }

    return TRUE;
}


/*=============================================================================
  8. SERIAL DEVICE NOTIFICATION REGISTRATION
=============================================================================*/

/*
    Purpose:
        Registers our window to receive serial device notifications.

    Parameters:
        None.

    Returns:
        TRUE if registration succeeds.
        FALSE if registration fails.
*/
static BOOL registerSerialNotifications(void)
{
    DEV_BROADCAST_DEVICEINTERFACE_W notificationFilter = { 0 };

    /*
        Initialize the notification filter.

        This tells Windows which device interface category
        our application wants to monitor.
    */

    notificationFilter.dbcc_size =
        sizeof(DEV_BROADCAST_DEVICEINTERFACE_W);

    notificationFilter.dbcc_devicetype =
        DBT_DEVTYP_DEVICEINTERFACE;

    notificationFilter.dbcc_classguid =
        SERIAL_PORT_INTERFACE_GUID;

    /*
        Register our message-only window for device notifications.
    */
    g_appState.notificationHandle = RegisterDeviceNotificationW(
        g_appState.messageWindow,     /* hRecipient: Window receiving notifications. */

        &notificationFilter,          /* NotificationFilter: Serial interface filter. */

        DEVICE_NOTIFY_WINDOW_HANDLE   /* Flags: Recipient is a window handle. */
    );

    if (g_appState.notificationHandle == NULL)
    {
        DWORD error = GetLastError();

        fwprintf(
            stderr,
            L"RegisterDeviceNotificationW failed. Error: %lu\n",
            error
        );

        return FALSE;
    }

    g_appState.notificationRegistered = TRUE;

    return TRUE;
}


/*=============================================================================
  9. SNAPSHOT SEARCH FUNCTION
=============================================================================*/

/*
    Purpose:
        Checks whether a COM port name already exists in a snapshot.

    snapshot:
        Pointer to the snapshot being searched.

    portName:
        COM port name to search for.

    Returns:
        TRUE if the name exists.
        FALSE otherwise.
*/
static BOOL snapshotContainsPort(
    const ComPortSnapshot *snapshot,
    const WCHAR *portName
)
{
    size_t index;

    for (index = 0; index < snapshot->count; index++)
    {
        /*
            Compare names without considering letter case.

            COM5 and com5 are treated as the same port name.
        */
        if (_wcsicmp(
            snapshot->names[index],
            portName
        ) == 0)
        {
            return TRUE;
        }
    }

    return FALSE;
}


/*=============================================================================
  10. RETRIEVE THE COM PORT NAME
=============================================================================*/

/*
    Purpose:
        Retrieves and validates one device's COM port name.

    deviceInfoSet:
        Device information set containing the device.

    deviceInfoData:
        Structure identifying the device instance.

    portName:
        Destination buffer for the COM port name.

    bufferCapacity:
        Number of WCHAR elements available in the destination buffer.

    Returns:
        TRUE if a valid COM port name is retrieved.
        FALSE if retrieval or validation fails.
*/
static BOOL getComPortName(
    HDEVINFO deviceInfoSet,
    SP_DEVINFO_DATA *deviceInfoData,
    WCHAR *portName,
    size_t bufferCapacity
)
{
    HKEY deviceRegistryKey = INVALID_HANDLE_VALUE;

    DWORD valueType = 0;
    DWORD valueSize = 0;

    LSTATUS registryStatus;

    size_t characterCount;

    if (deviceInfoSet == INVALID_HANDLE_VALUE ||
        deviceInfoData == NULL ||
        portName == NULL ||
        bufferCapacity == 0)
    {
        return FALSE;
    }

    /* Initialize the destination string. */
    portName[0] = L'\0';

    /*
        Open the device-specific hardware registry key.
    */
    deviceRegistryKey = SetupDiOpenDevRegKey(
        deviceInfoSet,          /* DeviceInfoSet: Device information collection. */

        deviceInfoData,         /* DeviceInfoData: Identifies the device. */

        DICS_FLAG_GLOBAL,       /* Scope: Open the global device registry key. */

        0,                      /* HwProfile: Not used for global scope. */

        DIREG_DEV,              /* KeyType: Open the device hardware key. */

        KEY_QUERY_VALUE         /* samDesired: Request permission to query values. */
    );

    if (deviceRegistryKey == INVALID_HANDLE_VALUE)
    {
        DWORD error = GetLastError();

        fwprintf(
            stderr,
            L"SetupDiOpenDevRegKey failed. Error: %lu\n",
            error
        );

        return FALSE;
    }

    /*
        Prepare the maximum destination buffer size in bytes.
    */
    valueSize = (DWORD)(bufferCapacity * sizeof(WCHAR));

    /*
        Retrieve the PortName registry value.
    */
    registryStatus = RegQueryValueExW(
        deviceRegistryKey,      /* hKey: Opened device registry key. */

        L"PortName",            /* lpValueName: Registry value to retrieve. */

        NULL,                   /* lpReserved: Reserved; must be NULL. */

        &valueType,             /* lpType: Receives the registry data type. */

        (LPBYTE)portName,       /* lpData: Destination buffer for registry data. */

        &valueSize              /* lpcbData: Buffer size and returned data size. */
    );

    /*
        Registry functions return LSTATUS directly.
        They do not use GetLastError() for this operation.
    */
    if (registryStatus != ERROR_SUCCESS)
    {
        fwprintf(
            stderr,
            L"RegQueryValueExW failed. Status: %ld\n",
            registryStatus
        );

        RegCloseKey(
            deviceRegistryKey       /* hKey: Registry key to close. */
        );

        return FALSE;
    }

    /*
        We expect a REG_SZ Unicode string.
    */
    if (valueType != REG_SZ ||
        valueSize < sizeof(WCHAR) ||
        valueSize > bufferCapacity * sizeof(WCHAR) ||
        valueSize % sizeof(WCHAR) != 0)
    {
        fwprintf(
            stderr,
            L"Invalid PortName registry value.\n"
        );

        RegCloseKey(
            deviceRegistryKey       /* hKey: Registry key to close. */
        );

        return FALSE;
    }

    characterCount = valueSize / sizeof(WCHAR);

    /*
        The final WCHAR must be the null terminator.
    */
    if (portName[characterCount - 1] != L'\0')
    {
        fwprintf(
            stderr,
            L"PortName is not null-terminated.\n"
        );

        RegCloseKey(
            deviceRegistryKey       /* hKey: Registry key to close. */
        );

        return FALSE;
    }

    /*
        Reject an empty COM port name.
    */
    if (portName[0] == L'\0')
    {
        fwprintf(
            stderr,
            L"PortName is empty.\n"
        );

        RegCloseKey(
            deviceRegistryKey       /* hKey: Registry key to close. */
        );

        return FALSE;
    }

    /*
        Close the registry key after retrieving its value.
    */
    registryStatus = RegCloseKey(
        deviceRegistryKey           /* hKey: Registry key to close. */
    );

    if (registryStatus != ERROR_SUCCESS)
    {
        fwprintf(
            stderr,
            L"RegCloseKey failed. Status: %ld\n",
            registryStatus
        );

        return FALSE;
    }

    return TRUE;
}


/*
    Purpose:
        Enumerates all currently present serial COM ports.

    snapshot:
        Destination structure receiving the discovered COM port names.

    Returns:
        TRUE if enumeration completes successfully.
        FALSE if enumeration fails.
*/
static BOOL enumerateComPorts(ComPortSnapshot *snapshot)
{
    HDEVINFO deviceInfoSet = INVALID_HANDLE_VALUE;

    SP_DEVICE_INTERFACE_DATA interfaceData;

    SP_DEVINFO_DATA deviceInfoData;

    PSP_DEVICE_INTERFACE_DETAIL_DATA_W detailData = NULL;

    DWORD requiredSize = 0;

    DWORD memberIndex;

    DWORD error;

    WCHAR portName[MAX_COM_PORT_NAME_CHARS];

    if (snapshot == NULL)
    {
        return FALSE;
    }

    /*
        Reset the snapshot before starting enumeration.
    */
    snapshot->count = 0;

    /*
        Retrieve the currently present serial device interfaces.
    */
    deviceInfoSet = SetupDiGetClassDevsW(
        &SERIAL_PORT_INTERFACE_GUID,       /* ClassGuid: Serial device interface GUID. */

        NULL,                              /* Enumerator: No specific bus filter. */

        NULL,                              /* hwndParent: No parent window. */

        DIGCF_PRESENT |                    /* Include currently present devices. */
        DIGCF_DEVICEINTERFACE              /* Retrieve device interfaces. */
    );

    if (deviceInfoSet == INVALID_HANDLE_VALUE)
    {
        error = GetLastError();

        fwprintf(
            stderr,
            L"SetupDiGetClassDevsW failed. Error: %lu\n",
            error
        );

        return FALSE;
    }

    /*
        Enumerate interfaces using indexes starting at zero.
    */
    for (memberIndex = 0; ; memberIndex++)
    {
        ZeroMemory(
            &interfaceData,                /* Destination structure to initialize. */
            sizeof(interfaceData)           /* Number of bytes to initialize. */
        );

        interfaceData.cbSize =
            sizeof(SP_DEVICE_INTERFACE_DATA);

        /*
            Retrieve the interface at the current index.
        */
        if (!SetupDiEnumDeviceInterfaces(
            deviceInfoSet,                  /* DeviceInfoSet: Device collection. */

            NULL,                           /* DeviceInfoData: No device-specific filter. */

            &SERIAL_PORT_INTERFACE_GUID,    /* InterfaceClassGuid: Serial interface GUID. */

            memberIndex,                    /* MemberIndex: Current interface index. */

            &interfaceData                  /* DeviceInterfaceData: Receives interface data. */
        ))
        {
            error = GetLastError();

            /*
                ERROR_NO_MORE_ITEMS means enumeration is complete.
            */
            if (error == ERROR_NO_MORE_ITEMS)
            {
                break;
            }

            fwprintf(
                stderr,
                L"SetupDiEnumDeviceInterfaces failed. Error: %lu\n",
                error
            );

            SetupDiDestroyDeviceInfoList(
                deviceInfoSet                /* DeviceInfoSet: Collection to release. */
            );

            return FALSE;
        }

        /*
            First call:
            Ask Windows for the required detail-buffer size.

            A NULL detail buffer and zero size are intentional.
            ERROR_INSUFFICIENT_BUFFER is expected.
        */
        requiredSize = 0;

        SetupDiGetDeviceInterfaceDetailW(
            deviceInfoSet,                  /* DeviceInfoSet: Device collection. */

            &interfaceData,                 /* DeviceInterfaceData: Selected interface. */

            NULL,                           /* DeviceInterfaceDetailData: Size query only. */

            0,                              /* DeviceInterfaceDetailDataSize: No buffer supplied. */

            &requiredSize,                  /* RequiredSize: Receives required buffer size. */

            NULL                            /* DeviceInfoData: Not needed during size query. */
        );

        error = GetLastError();

        if (error != ERROR_INSUFFICIENT_BUFFER ||
            requiredSize == 0)
        {
            fwprintf(
                stderr,
                L"Unable to determine interface detail size. Error: %lu\n",
                error
            );

            SetupDiDestroyDeviceInfoList(
                deviceInfoSet                /* DeviceInfoSet: Collection to release. */
            );

            return FALSE;
        }

        /*
            Allocate the required interface-detail buffer.
        */
        detailData = (PSP_DEVICE_INTERFACE_DETAIL_DATA_W)
            malloc(requiredSize);

        if (detailData == NULL)
        {
            fwprintf(
                stderr,
                L"Memory allocation for device details failed.\n"
            );

            SetupDiDestroyDeviceInfoList(
                deviceInfoSet                /* DeviceInfoSet: Collection to release. */
            );

            return FALSE;
        }

        /*
            Initialize the required structure-size field.
        */
        detailData->cbSize =
            sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

        /*
            Prepare the associated device-information structure.
        */
        ZeroMemory(
            &deviceInfoData,                /* Destination structure to initialize. */
            sizeof(deviceInfoData)          /* Number of bytes to initialize. */
        );

        deviceInfoData.cbSize =
            sizeof(SP_DEVINFO_DATA);

        /*
            Second call:
            Retrieve interface details and the associated device information.
        */
        if (!SetupDiGetDeviceInterfaceDetailW(
            deviceInfoSet,                  /* DeviceInfoSet: Device collection. */

            &interfaceData,                 /* DeviceInterfaceData: Selected interface. */

            detailData,                     /* DeviceInterfaceDetailData: Receives device path. */

            requiredSize,                   /* DeviceInterfaceDetailDataSize: Allocated buffer size. */

            NULL,                           /* RequiredSize: Not needed during retrieval. */

            &deviceInfoData                 /* DeviceInfoData: Receives associated device info. */
        ))
        {
            error = GetLastError();

            fwprintf(
                stderr,
                L"SetupDiGetDeviceInterfaceDetailW failed. Error: %lu\n",
                error
            );

            free(detailData);

            SetupDiDestroyDeviceInfoList(
                deviceInfoSet                /* DeviceInfoSet: Collection to release. */
            );

            return FALSE;
        }

        /*
            We need SP_DEVINFO_DATA, not the device path,
            to retrieve the device-specific PortName value.

            Release the temporary detail buffer.
        */
        free(detailData);

        detailData = NULL;

        /*
            Retrieve the COM port name from the device registry key.
        */
        if (!getComPortName(
            deviceInfoSet,                  /* DeviceInfoSet: Device collection. */

            &deviceInfoData,                /* DeviceInfoData: Identifies this device. */

            portName,                       /* portName: Destination COM name buffer. */

            MAX_COM_PORT_NAME_CHARS        /* bufferCapacity: Destination capacity. */
        ))
        {
            fwprintf(
                stderr,
                L"Unable to retrieve one COM port name. "
                L"Snapshot enumeration aborted.\n"
            );

            SetupDiDestroyDeviceInfoList(
                deviceInfoSet                /* DeviceInfoSet: Collection to release. */
            );

            return FALSE;
        }

        /*
            Avoid storing duplicate COM port names.
        */
        if (snapshotContainsPort(
            snapshot,                       /* snapshot: Current snapshot. */

            portName                        /* portName: Name to search for. */
        ))
        {
            continue;
        }

        /*
            Check capacity before storing another COM port.
        */
        if (snapshot->count >= MAX_COM_PORTS)
        {
            fwprintf(
                stderr,
                L"COM port snapshot capacity exceeded.\n"
            );

            SetupDiDestroyDeviceInfoList(
                deviceInfoSet                /* DeviceInfoSet: Collection to release. */
            );

            return FALSE;
        }

        /*
            Copy the validated COM port name into the snapshot.
        */
        if (wcscpy_s(
            snapshot->names[snapshot->count], /* Destination: Next available array entry. */

            MAX_COM_PORT_NAME_CHARS,          /* Destination capacity in WCHAR elements. */

            portName                          /* Source: Retrieved COM port name. */
        ) != 0)
        {
            fwprintf(
                stderr,
                L"Failed to copy COM port name.\n"
            );

            SetupDiDestroyDeviceInfoList(
                deviceInfoSet                /* DeviceInfoSet: Collection to release. */
            );

            return FALSE;
        }

        snapshot->count++;
    }

    /*
        Release the device information collection.
    */
    if (!SetupDiDestroyDeviceInfoList(
        deviceInfoSet                       /* DeviceInfoSet: Collection to destroy. */
    ))
    {
        error = GetLastError();

        fwprintf(
            stderr,
            L"SetupDiDestroyDeviceInfoList failed. Error: %lu\n",
            error
        );

        return FALSE;
    }

    return TRUE;
}


/*=============================================================================
  12. COMPARE TWO COM PORT SNAPSHOTS
=============================================================================*/

/*
    Purpose:
        Compares the previous and current COM port snapshots.

    previous:
        Previously stored COM port snapshot.

    current:
        Newly enumerated COM port snapshot.

    Returns:
        No value. Prints added and removed COM ports.
*/
static void compareSnapshots(
    const ComPortSnapshot *previous,
    const ComPortSnapshot *current
)
{
    size_t index;

    BOOL changeDetected = FALSE;

    /*
        Find COM ports present in the current snapshot
        but absent from the previous snapshot.
    */
    for (index = 0; index < current->count; index++)
    {
        if (!snapshotContainsPort(
            previous,                       /* snapshot: Previously stored list. */

            current->names[index]           /* portName: Current COM port name. */
        ))
        {
            wprintf(
                L"[DEVICE] %ls added\n",
                current->names[index]
            );

            changeDetected = TRUE;
        }
    }

    /*
        Find COM ports present in the previous snapshot
        but absent from the current snapshot.
    */
    for (index = 0; index < previous->count; index++)
    {
        if (!snapshotContainsPort(
            current,                        /* snapshot: Newly discovered list. */

            previous->names[index]          /* portName: Previously stored COM name. */
        ))
        {
            wprintf(
                L"[DEVICE] %ls removed\n",
                previous->names[index]
            );

            changeDetected = TRUE;
        }
    }

    if (!changeDetected)
    {
        wprintf(
            L"[INFO] No COM port name changes detected.\n"
        );
    }
}


/*=============================================================================
  13. REFRESH THE COM PORT SNAPSHOT
=============================================================================*/

/*
    Purpose:
        Refreshes the COM port list and compares it with the previous list.

    Parameters:
        None.

    Returns:
        TRUE if enumeration and comparison succeed.
        FALSE if enumeration fails.
*/
static BOOL refreshComPortSnapshot(void)
{
    ComPortSnapshot currentSnapshot = { 0 };

    /*
        Build a fresh snapshot.

        Do not modify the previous snapshot if enumeration fails.
    */
    if (!enumerateComPorts(
        &currentSnapshot               /* snapshot: Receives newly discovered COM ports. */
    ))
    {
        fwprintf(
            stderr,
            L"Unable to refresh COM port snapshot. "
            L"Previous snapshot retained.\n"
        );

        return FALSE;
    }

    /*
        Compare old and new snapshots.
    */
    compareSnapshots(
        &g_appState.previousSnapshot,   /* previous: Previously stored snapshot. */

        &currentSnapshot                /* current: Newly discovered snapshot. */
    );

    /*
        Replace the old snapshot with the successfully retrieved one.
    */
    g_appState.previousSnapshot = currentSnapshot;

    return TRUE;
}


/*=============================================================================
  14. WINDOWS MESSAGE HANDLER
=============================================================================*/

/*
    Purpose:
        Handles messages delivered to the message-only window.

    hwnd:
        Handle of the window receiving the message.

    message:
        Windows message identifier.

    wParam:
        Additional information associated with the message.

    lParam:
        Additional information or pointer to message data.

    Returns:
        Appropriate Windows message-processing result.
*/
static LRESULT CALLBACK windowProcedure(
    HWND hwnd,
    UINT message,
    WPARAM wParam,
    LPARAM lParam
)
{
    switch (message)
    {
        case WM_DEVICECHANGE:
{
    wprintf(
        L"\n[DEBUG] WM_DEVICECHANGE received. Event = 0x%04X\n",
        (unsigned int)wParam
    );

    fflush(stdout);

    if (wParam == DBT_DEVICEARRIVAL ||
        wParam == DBT_DEVICEREMOVECOMPLETE)
    {
        if (lParam != 0)
        {
            PDEV_BROADCAST_HDR header =
                (PDEV_BROADCAST_HDR)lParam;

            wprintf(
                L"[DEBUG] Device type = %lu\n",
                header->dbch_devicetype
            );

            if (header->dbch_devicetype ==
                DBT_DEVTYP_DEVICEINTERFACE)
            {
                PDEV_BROADCAST_DEVICEINTERFACE_W deviceInfo =
                    (PDEV_BROADCAST_DEVICEINTERFACE_W)lParam;

                if (IsEqualGUID(
                    &deviceInfo->dbcc_classguid,
                    &SERIAL_PORT_INTERFACE_GUID
                ))
                {
                    wprintf(
                        L"[DEBUG] Serial interface notification received.\n"
                    );

                    g_appState.deviceChangePending = TRUE;
                }
                else
                {
                    wprintf(
                        L"[DEBUG] Different device interface GUID.\n"
                    );
                }
            }
            else if (header->dbch_devicetype == DBT_DEVTYP_PORT)
            {
                PDEV_BROADCAST_PORT_W portInfo =
                    (PDEV_BROADCAST_PORT_W)lParam;

                wprintf(
                    L"[DEBUG] Port notification: %ls\n",
                    portInfo->dbcp_name
                );

                g_appState.deviceChangePending = TRUE;
            }
            else
            {
                wprintf(
                    L"[DEBUG] Another device notification type.\n"
                );
            }
        }
    }
    else if (wParam == DBT_DEVNODES_CHANGED)
    {
        wprintf(
            L"[DEBUG] Device nodes changed.\n"
        );

        g_appState.deviceChangePending = TRUE;
    }

    fflush(stdout);

    return 0;
}

        case WM_DESTROY:
        {
            /*
                Tell the message loop to stop.
            */
            PostQuitMessage(
                0       /* nExitCode: Exit code placed in WM_QUIT. */
            );

            return 0;
        }

        default:
        {
            /*
                Allow Windows to process messages we do not handle.
            */
            return DefWindowProcW(
                hwnd,       /* hWnd: Window receiving the message. */

                message,    /* Msg: Message identifier. */

                wParam,     /* wParam: Additional message information. */

                lParam      /* lParam: Additional message information. */
            );
        }
    }
}


/*=============================================================================
  15. WINDOWS MESSAGE LOOP
=============================================================================*/

/*
    Purpose:
        Runs the Windows message loop.

    Parameters:
        None.

    Returns:
        TRUE when the message loop exits normally.
        FALSE if message retrieval fails.
*/
static BOOL runMessageLoop(void)
{
    MSG message;

    int messageResult;

    wprintf(
        L"\nWatching for serial COM port changes...\n"
    );

    wprintf(
        L"Press Ctrl+C to stop.\n\n"
    );

    while (TRUE)
    {
        /*
            Retrieve the next message from this thread's queue.

            GetMessageW waits when no message is available.
        */
        messageResult = GetMessageW(
            &message,       /* lpMsg: Receives the retrieved message. */

            NULL,           /* hWnd: No specific window filter. */

            0,              /* wMsgFilterMin: Retrieve all message types. */

            0               /* wMsgFilterMax: Retrieve all message types. */
        );

        /*
            -1 means GetMessageW failed.
        */
        if (messageResult == -1)
        {
            DWORD error = GetLastError();

            fwprintf(
                stderr,
                L"GetMessageW failed. Error: %lu\n",
                error
            );

            return FALSE;
        }

        /*
            Zero means WM_QUIT was received.
        */
        if (messageResult == 0)
        {
            break;
        }

        /*
            Translate keyboard messages when applicable.
        */
        TranslateMessage(
            &message          /* lpMsg: Message to translate. */
        );

        /*
            Dispatch the message to the appropriate window procedure.
        */
        DispatchMessageW(
            &message          /* lpMsg: Message to dispatch. */
        );

        /*
            Process a pending COM port snapshot refresh.
        */
        if (g_appState.deviceChangePending)
{
    wprintf(L"\n[DEBUG] Processing pending snapshot refresh...\n");

    g_appState.deviceChangePending = FALSE;

    if (refreshComPortSnapshot())
    {
        wprintf(L"[DEBUG] Snapshot refresh completed.\n");
    }
    else
    {
        wprintf(L"[DEBUG] Snapshot refresh failed.\n");
    }

    fflush(stdout);
}
    }

    return TRUE;
}


/*=============================================================================
  16. CONSOLE CTRL+C HANDLER
=============================================================================*/

/*
    Purpose:
        Handles console shutdown requests such as Ctrl+C.

    controlType:
        Identifies the console control event.

    Returns:
        TRUE if the event is handled.
        FALSE otherwise.
*/
static BOOL WINAPI consoleControlHandler(DWORD controlType)
{
    if (controlType == CTRL_C_EVENT ||
        controlType == CTRL_BREAK_EVENT)
    {
        /*
            Ask the main thread's message loop to exit.

            This callback can run on a separate thread.
        */
        PostThreadMessageW(
            g_mainThreadId,     /* idThread: Main application thread ID. */

            WM_QUIT,            /* Msg: Request message-loop termination. */

            0,                  /* wParam: No additional information. */

            0                   /* lParam: No additional information. */
        );

        return TRUE;
    }

    return FALSE;
}


/*=============================================================================
  17. RESOURCE CLEANUP
=============================================================================*/

/*
    Purpose:
        Releases registered notifications and window resources.

    classRegistered:
        Indicates whether the window class was successfully registered.

    consoleHandlerRegistered:
        Indicates whether the console control handler was registered.

    Returns:
        No value.
*/
static void cleanupWatcher(
    BOOL classRegistered,
    BOOL consoleHandlerRegistered
)
{
    /*
        Unregister the console control handler.
    */
    if (consoleHandlerRegistered)
    {
        SetConsoleCtrlHandler(
            consoleControlHandler,     /* HandlerRoutine: Handler to unregister. */

            FALSE                      /* Add: FALSE removes the handler. */
        );
    }

    /*
        Unregister device notifications first.
    */
    if (g_appState.notificationRegistered)
    {
        if (!UnregisterDeviceNotification(
            g_appState.notificationHandle    /* Handle: Registered notification handle. */
        ))
        {
            DWORD error = GetLastError();

            fwprintf(
                stderr,
                L"UnregisterDeviceNotification failed. Error: %lu\n",
                error
            );
        }

        g_appState.notificationHandle = NULL;

        g_appState.notificationRegistered = FALSE;
    }

    /*
        Destroy the message-only window.
    */
    if (g_appState.messageWindow != NULL)
    {
        if (!DestroyWindow(
            g_appState.messageWindow     /* hWnd: Window to destroy. */
        ))
        {
            DWORD error = GetLastError();

            fwprintf(
                stderr,
                L"DestroyWindow failed. Error: %lu\n",
                error
            );
        }

        g_appState.messageWindow = NULL;
    }

    /*
        Unregister the window class only if registration succeeded.
    */
    if (classRegistered)
    {
        if (!UnregisterClassW(
            WINDOW_CLASS_NAME,          /* lpClassName: Registered class name. */

            g_instance                  /* hInstance: Application instance. */
        ))
        {
            DWORD error = GetLastError();

            fwprintf(
                stderr,
                L"UnregisterClassW failed. Error: %lu\n",
                error
            );
        }
    }
}


/*=============================================================================
  18. MAIN FUNCTION
=============================================================================*/

/*
    Purpose:
        Initializes and runs the serial port hot-plug watcher.

    Parameters:
        None.

    Returns:
        EXIT_SUCCESS if the watcher stops normally.
        EXIT_FAILURE if initialization or message processing fails.
*/
int main(void)
{
    BOOL success = FALSE;

    BOOL classRegistered = FALSE;

    BOOL consoleHandlerRegistered = FALSE;

    size_t index;

    /*
        Store the ID of the main application thread.
    */
    g_mainThreadId = GetCurrentThreadId();

    /*
        Set the console title.
    */
    SetConsoleTitleW(
        APP_TITLE               /* lpConsoleTitle: New console window title. */
    );

    wprintf(
        L"========================================\n"
    );

    wprintf(
        L"       Serial Port Hot-Plug Watcher\n"
    );

    wprintf(
        L"========================================\n\n"
    );

    /*
        Retrieve the current application instance handle.
    */
    g_instance = GetModuleHandleW(
        NULL                    /* lpModuleName: NULL means current executable. */
    );

    if (g_instance == NULL)
    {
        DWORD error = GetLastError();

        fwprintf(
            stderr,
            L"GetModuleHandleW failed. Error: %lu\n",
            error
        );

        goto cleanup;
    }

    /*
        Step 1: Register the window class.
    */
    if (!registerWindowClass())
    {
        goto cleanup;
    }

    classRegistered = TRUE;

    /*
        Step 2: Create the message-only window.
    */
    if (!createMessageWindow())
    {
        goto cleanup;
    }

    /*
        Step 3: Register serial device notifications.

        Registering before the initial snapshot helps ensure that
        changes occurring during initialization can be processed.
    */
    if (!registerSerialNotifications())
    {
        goto cleanup;
    }

    /*
        Step 4: Register the Ctrl+C console handler.
    */
    if (!SetConsoleCtrlHandler(
        consoleControlHandler,     /* HandlerRoutine: Function handling console events. */

        TRUE                       /* Add: TRUE registers the handler. */
    ))
    {
        DWORD error = GetLastError();

        fwprintf(
            stderr,
            L"SetConsoleCtrlHandler failed. Error: %lu\n",
            error
        );

        goto cleanup;
    }

    consoleHandlerRegistered = TRUE;

    /*
        Step 5: Ensure the main thread has a message queue.

        Creating the message-only window normally creates one already.
        This call ensures that the queue exists before thread messages
        are posted to it.
    */
    PeekMessageW(
        &(MSG){ 0 },               /* lpMsg: Temporary message structure. */

        NULL,                      /* hWnd: No window filter. */

        WM_USER,                   /* wMsgFilterMin: Minimum message value. */

        WM_USER,                   /* wMsgFilterMax: Maximum message value. */

        PM_NOREMOVE                /* wRemoveMsg: Inspect without removing. */
    );

    /*
        Step 6: Take the initial COM port snapshot.
    */
    if (!enumerateComPorts(
        &g_appState.previousSnapshot    /* snapshot: Receives initial COM port list. */
    ))
    {
        fwprintf(
            stderr,
            L"Initial COM port enumeration failed.\n"
        );

        goto cleanup;
    }

    /*
        Display the initial snapshot.
    */
    wprintf(
        L"Initial COM ports (%zu):\n",
        g_appState.previousSnapshot.count
    );

    if (g_appState.previousSnapshot.count == 0)
    {
        wprintf(
            L"  No COM ports currently available.\n"
        );
    }

    for (index = 0;
         index < g_appState.previousSnapshot.count;
         index++)
    {
        wprintf(
            L"  %ls\n",
            g_appState.previousSnapshot.names[index]
        );
    }

    /*
        Step 7: Start the Windows message loop.

        The program remains active until WM_QUIT is received.
    */
    success = runMessageLoop();

cleanup:

    /*
        Release all successfully acquired Windows resources.
    */
    cleanupWatcher(
        classRegistered,               /* classRegistered: Whether class registration succeeded. */

        consoleHandlerRegistered       /* consoleHandlerRegistered: Whether handler was installed. */
    );

    if (success)
    {
        wprintf(
            L"\nWatcher stopped successfully.\n"
        );

        return EXIT_SUCCESS;
    }

    return EXIT_FAILURE;
}
