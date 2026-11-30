
/*
    cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe /link /LIBPATH:"C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0\um\x64" /LIBPATH:"C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0\km\x64" Setupapi.lib Hid.lib hidparse.lib
*/

#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>

#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <wctype.h>

/* Link the required Windows libraries */
#pragma comment(lib, "Setupapi.lib")
#pragma comment(lib, "Hid.lib")
#pragma comment(lib, "Hidparse.lib")



typedef enum
{
    HID_TYPE_ALL,
    HID_TYPE_KEYBOARD,
    HID_TYPE_MOUSE,
    HID_TYPE_GAMEPAD,
    HID_TYPE_JOYSTICK,
    HID_TYPE_OTHER,
    HID_TYPE_UNKNOWN

} HID_DEVICE_TYPE;

typedef struct
{
    DWORD totalInterfaces;
    DWORD displayedDevices;
    DWORD pathFailures;
    DWORD openFailures;
    DWORD attributeFailures;

} INVENTORY_STATS;



BOOL readLine(WCHAR buffer[], size_t size);

HID_DEVICE_TYPE getUserFilter(void);

BOOL equalsIgnoreCase(const WCHAR *str1, const WCHAR *str2);

const WCHAR* getDeviceTypeName(HID_DEVICE_TYPE type);

HID_DEVICE_TYPE getHIDDeviceType(
    HANDLE deviceHandle,
    USAGE *usagePage,
    USAGE *usage
);

BOOL matchesFilter(
    HID_DEVICE_TYPE actualType,
    HID_DEVICE_TYPE filterType
);

void processHIDInterface(
    HDEVINFO deviceInfoSet,
    SP_DEVICE_INTERFACE_DATA *interfaceData,
    HID_DEVICE_TYPE filterType,
    INVENTORY_STATS *stats
);


/* ---------------------------------------------------------
   FUNCTION 1: READ USER INPUT
   --------------------------------------------------------- */

/*
    Reads a complete line from the console.
    Removes the newline character.
*/

BOOL readLine(WCHAR buffer[], size_t size)
{
    if (fgetws(buffer, (int)size, stdin) == NULL)
    {
        return FALSE;
    }

    /* Remove newline characters from the input */
    buffer[wcscspn(buffer, L"\r\n")] = L'\0';

    return TRUE;
}


/* ---------------------------------------------------------
   FUNCTION 2: COMPARE STRINGS WITHOUT CASE SENSITIVITY
   --------------------------------------------------------- */

BOOL equalsIgnoreCase(const WCHAR *str1, const WCHAR *str2)
{
    while (*str1 && *str2)
    {
        if (towlower(*str1) != towlower(*str2))
        {
            return FALSE;
        }

        str1++;
        str2++;
    }

    return (*str1 == L'\0' && *str2 == L'\0');
}


/* ---------------------------------------------------------
   FUNCTION 3: GET DEVICE TYPE FILTER FROM USER
   --------------------------------------------------------- */

HID_DEVICE_TYPE getUserFilter(void)
{
    WCHAR input[50];

    wprintf(L"\nAvailable device types:\n");

    wprintf(L"1. Keyboard\n");
    wprintf(L"2. Mouse\n");
    wprintf(L"3. Gamepad\n");
    wprintf(L"4. Joystick\n");
    wprintf(L"5. Other\n");
    wprintf(L"6. Unknown\n");

    wprintf(L"\nEnter device type: ");

    if (!readLine(input, 50))
    {
        return HID_TYPE_ALL;
    }

    if (equalsIgnoreCase(input, L"keyboard") ||
        wcscmp(input, L"1") == 0)
    {
        return HID_TYPE_KEYBOARD;
    }

    if (equalsIgnoreCase(input, L"mouse") ||
        wcscmp(input, L"2") == 0)
    {
        return HID_TYPE_MOUSE;
    }

    if (equalsIgnoreCase(input, L"gamepad") ||
        wcscmp(input, L"3") == 0)
    {
        return HID_TYPE_GAMEPAD;
    }

    if (equalsIgnoreCase(input, L"joystick") ||
        wcscmp(input, L"4") == 0)
    {
        return HID_TYPE_JOYSTICK;
    }

    if (equalsIgnoreCase(input, L"other") ||
        wcscmp(input, L"5") == 0)
    {
        return HID_TYPE_OTHER;
    }

    if (equalsIgnoreCase(input, L"unknown") ||
        wcscmp(input, L"6") == 0)
    {
        return HID_TYPE_UNKNOWN;
    }

    wprintf(L"Invalid device type. Showing all devices instead.\n");

    return HID_TYPE_ALL;
}


/* ---------------------------------------------------------
   FUNCTION 4: GET DEVICE TYPE NAME
   --------------------------------------------------------- */

const WCHAR* getDeviceTypeName(HID_DEVICE_TYPE type)
{
    switch (type)
    {
        case HID_TYPE_KEYBOARD:
            return L"Keyboard";

        case HID_TYPE_MOUSE:
            return L"Mouse";

        case HID_TYPE_GAMEPAD:
            return L"Gamepad";

        case HID_TYPE_JOYSTICK:
            return L"Joystick";

        case HID_TYPE_OTHER:
            return L"Other HID Device";

        case HID_TYPE_UNKNOWN:
            return L"Unknown";

        default:
            return L"All";
    }
}


/* ---------------------------------------------------------
   FUNCTION 5: IDENTIFY HID DEVICE TYPE
   --------------------------------------------------------- */

/*
    HidD_GetPreparsedData()
        Retrieves HID capability information.

    HidP_GetCaps()
        Retrieves Usage Page and Usage.

    HidD_FreePreparsedData()
        Releases the allocated capability information.
*/

HID_DEVICE_TYPE getHIDDeviceType(
    HANDLE deviceHandle,
    USAGE *usagePage,
    USAGE *usage
)
{
    PHIDP_PREPARSED_DATA preparsedData = NULL;

    HIDP_CAPS capabilities = {0};

    NTSTATUS status;

    HID_DEVICE_TYPE deviceType = HID_TYPE_UNKNOWN;


    /* Get the device's HID capability data */
    if (!HidD_GetPreparsedData(
        deviceHandle,               // Opened HID device handle
        &preparsedData              // Output: preparsed data pointer
    ))
    {
        return HID_TYPE_UNKNOWN;
    }


    /* Read Usage Page and Usage from the capability data */
    status = HidP_GetCaps(
        preparsedData,              // HID preparsed data
        &capabilities               // Output: HID capabilities
    );


    if (status == HIDP_STATUS_SUCCESS)
    {
        *usagePage = capabilities.UsagePage;
        *usage = capabilities.Usage;

        /*
            Generic Desktop Usage Page = 0x01

            Usage values:
            0x02 = Mouse
            0x04 = Joystick
            0x05 = Gamepad
            0x06 = Keyboard
        */

        if (capabilities.UsagePage == 0x01)
        {
            switch (capabilities.Usage)
            {
                case 0x02:
                    deviceType = HID_TYPE_MOUSE;
                    break;

                case 0x04:
                    deviceType = HID_TYPE_JOYSTICK;
                    break;

                case 0x05:
                    deviceType = HID_TYPE_GAMEPAD;
                    break;

                case 0x06:
                    deviceType = HID_TYPE_KEYBOARD;
                    break;

                default:
                    deviceType = HID_TYPE_OTHER;
                    break;
            }
        }
        else
        {
            deviceType = HID_TYPE_OTHER;
        }
    }


    /* Release HID capability data */
    HidD_FreePreparsedData(preparsedData);

    return deviceType;
}


/* ---------------------------------------------------------
   FUNCTION 6: CHECK WHETHER DEVICE MATCHES FILTER
   --------------------------------------------------------- */

BOOL matchesFilter(
    HID_DEVICE_TYPE actualType,
    HID_DEVICE_TYPE filterType
)
{
    /* All means no device-type restriction */
    if (filterType == HID_TYPE_ALL)
    {
        return TRUE;
    }

    return actualType == filterType;
}


/* ---------------------------------------------------------
   FUNCTION 7: PROCESS ONE HID INTERFACE
   --------------------------------------------------------- */

/*
    This function:

    1. Retrieves the device path.
    2. Opens the HID interface.
    3. Retrieves VID, PID and version.
    4. Identifies the HID device type.
    5. Applies the user's filter.
    6. Prints the matching device.
    7. Releases allocated resources.
*/

void processHIDInterface(
    HDEVINFO deviceInfoSet,
    SP_DEVICE_INTERFACE_DATA *interfaceData,
    HID_DEVICE_TYPE filterType,
    INVENTORY_STATS *stats
)
{
    DWORD requiredSize = 0;

    DWORD errorCode;

    PSP_DEVICE_INTERFACE_DETAIL_DATA_W detailData = NULL;

    HANDLE deviceHandle = INVALID_HANDLE_VALUE;

    HIDD_ATTRIBUTES attributes = {0};

    BOOL attributesAvailable = FALSE;

    BOOL deviceOpened = FALSE;

    USAGE usagePage = 0;

    USAGE usage = 0;

    HID_DEVICE_TYPE deviceType = HID_TYPE_UNKNOWN;


    /* -----------------------------------------------------
       STEP 1: FIND REQUIRED BUFFER SIZE
       ----------------------------------------------------- */

    SetupDiGetDeviceInterfaceDetailW(
        deviceInfoSet,              // Collection containing HID interfaces
        interfaceData,              // Interface whose path we need
        NULL,                       // No output buffer allocated yet
        0,                          // Current buffer size is zero
        &requiredSize,              // Output: required buffer size
        NULL                        // No additional device information
    );


    /*
        The first call normally returns FALSE with
        ERROR_INSUFFICIENT_BUFFER.

        We need the required size before allocating memory.
    */

    if (requiredSize == 0)
    {
        stats->pathFailures++;

        wprintf(L"Unable to determine device path buffer size.\n");

        return;
    }


    /* -----------------------------------------------------
       STEP 2: ALLOCATE MEMORY FOR DEVICE PATH
       ----------------------------------------------------- */

    detailData = (PSP_DEVICE_INTERFACE_DETAIL_DATA_W)
        malloc(requiredSize);

    if (detailData == NULL)
    {
        stats->pathFailures++;

        wprintf(L"Memory allocation failed.\n");

        return;
    }


    /* Tell Windows the detail structure size */
    detailData->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);


    /* -----------------------------------------------------
       STEP 3: RETRIEVE ACTUAL DEVICE PATH
       ----------------------------------------------------- */

    if (!SetupDiGetDeviceInterfaceDetailW(
        deviceInfoSet,              // Collection containing HID interfaces
        interfaceData,              // Interface whose path we need
        detailData,                 // Output: receives device path
        requiredSize,               // Size of allocated buffer
        NULL,                       // Required size already obtained
        NULL                        // No additional device information
    ))
    {
        errorCode = GetLastError();

        stats->pathFailures++;

        wprintf(
            L"Failed to retrieve device path. Error: %lu\n",
            errorCode
        );

        free(detailData);

        return;
    }


    /* -----------------------------------------------------
       STEP 4: OPEN THE HID DEVICE
       ----------------------------------------------------- */

    deviceHandle = CreateFileW(
        detailData->DevicePath,     // Device path from Windows
        0,                          // No read/write data access requested
        FILE_SHARE_READ |           // Allow other readers
        FILE_SHARE_WRITE,           // Allow other writers
        NULL,                       // Default security attributes
        OPEN_EXISTING,              // Open an existing device
        0,                          // No special file flags
        NULL                        // No template handle
    );


    if (deviceHandle == INVALID_HANDLE_VALUE)
    {
        errorCode = GetLastError();

        stats->openFailures++;

        wprintf(
            L"\nUnable to open HID interface. Error: %lu\n",
            errorCode
        );
    }
    else
    {
        deviceOpened = TRUE;


        /* -------------------------------------------------
           STEP 5: RETRIEVE VID, PID AND VERSION
           ------------------------------------------------- */

        attributes.Size = sizeof(HIDD_ATTRIBUTES);
        // Tell Windows the size of the attributes structure

        if (HidD_GetAttributes(
            deviceHandle,           // Opened HID device handle
            &attributes             // Output: receives hardware attributes
        ))
        {
            attributesAvailable = TRUE;
        }
        else
        {
            stats->attributeFailures++;

            wprintf(L"Unable to retrieve device attributes.\n");
        }


        /* -------------------------------------------------
           STEP 6: IDENTIFY DEVICE TYPE
           ------------------------------------------------- */

        deviceType = getHIDDeviceType(
            deviceHandle,           // Opened HID device handle
            &usagePage,             // Output: receives usage page
            &usage                  // Output: receives usage
        );
    }


    /* -----------------------------------------------------
       STEP 7: APPLY DEVICE TYPE FILTER
       ----------------------------------------------------- */

    if (!matchesFilter(deviceType, filterType))
    {
        /* Close handle before leaving */
        if (deviceOpened)
        {
            CloseHandle(deviceHandle);
        }

        free(detailData);

        return;
    }


    /* -----------------------------------------------------
       STEP 8: PRINT DEVICE INFORMATION
       ----------------------------------------------------- */

    stats->displayedDevices++;

    wprintf(L"\n============================================\n");

    wprintf(
        L"Device %lu\n",
        stats->displayedDevices
    );

    wprintf(L"============================================\n");


    /* Print the actual HID device path */
    wprintf(
        L"Device Path : %ls\n",
        detailData->DevicePath
    );


    /* Print device type */
    wprintf(
        L"Device Type : %ls\n",
        getDeviceTypeName(deviceType)
    );


    /* Print usage information */
    wprintf(
        L"Usage Page  : 0x%04X\n",
        usagePage
    );

    wprintf(
        L"Usage       : 0x%04X\n",
        usage
    );


    /* Print hardware attributes if available */
    if (attributesAvailable)
    {
        wprintf(
            L"Vendor ID   : %04X\n",
            attributes.VendorID
        );

        wprintf(
            L"Product ID  : %04X\n",
            attributes.ProductID
        );

        wprintf(
            L"Version     : %04X\n",
            attributes.VersionNumber
        );
    }
    else
    {
        wprintf(L"Vendor ID   : Unavailable\n");
        wprintf(L"Product ID  : Unavailable\n");
        wprintf(L"Version     : Unavailable\n");
    }


    /* -----------------------------------------------------
       STEP 9: RELEASE RESOURCES
       ----------------------------------------------------- */

    if (deviceOpened)
    {
        CloseHandle(deviceHandle);
        // Close the opened HID interface
    }

    free(detailData);
    // Release allocated device path buffer
}


/* ---------------------------------------------------------
   MAIN FUNCTION
   --------------------------------------------------------- */

int main(void)
{
    GUID hidGuid;

    HDEVINFO deviceInfoSet;

    SP_DEVICE_INTERFACE_DATA interfaceData;

    DWORD index = 0;

    BOOL enumerationSuccess;

    DWORD errorCode;

    WCHAR input[50];

    long choice;

    WCHAR *endPointer;

    HID_DEVICE_TYPE filterType = HID_TYPE_ALL;

    INVENTORY_STATS stats = {0};


    /* -----------------------------------------------------
       STEP 1: DISPLAY MENU
       ----------------------------------------------------- */

    wprintf(L"\n========== HID DEVICE INVENTORY ==========\n");

    wprintf(L"1. List all HID devices\n");
    wprintf(L"2. Filter by device type\n");

    wprintf(L"\nEnter your choice: ");


    if (!readLine(input, 50))
    {
        wprintf(L"Unable to read input.\n");
        return 1;
    }


    /* Convert menu input into an integer */
    choice = wcstol(input, &endPointer, 10);

    /* Allow trailing spaces after the number */
    while (iswspace(*endPointer))
    {
        endPointer++;
    }

    if (*endPointer != L'\0' || (choice != 1 && choice != 2))
    {
        wprintf(L"Invalid menu choice.\n");
        return 1;
    }


    if (choice == 2)
    {
        filterType = getUserFilter();
    }


    /* -----------------------------------------------------
       STEP 2: GET HID INTERFACE GUID
       ----------------------------------------------------- */

    HidD_GetHidGuid(
        &hidGuid                     // Output: receives HID interface GUID
    );


    /* -----------------------------------------------------
       STEP 3: GET PRESENT HID INTERFACE COLLECTION
       ----------------------------------------------------- */

    deviceInfoSet = SetupDiGetClassDevsW(
        &hidGuid,                    // Search for HID interfaces
        NULL,                        // No enumerator-name restriction
        NULL,                        // No parent window
        DIGCF_PRESENT |              // Only currently present devices
        DIGCF_DEVICEINTERFACE        // Request device interfaces
    );


    if (deviceInfoSet == INVALID_HANDLE_VALUE)
    {
        errorCode = GetLastError();

        wprintf(
            L"Failed to get HID device information. Error: %lu\n",
            errorCode
        );

        return 1;
    }


    /* -----------------------------------------------------
       STEP 4: ENUMERATE HID INTERFACES
       ----------------------------------------------------- */

    wprintf(L"\nStarting HID device enumeration...\n");


    while (1)
    {
        /* Initialize the interface information structure */
        ZeroMemory(&interfaceData, sizeof(interfaceData));

        interfaceData.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);
        // Tell Windows the structure size


        /* Get one HID interface at the current index */
        enumerationSuccess = SetupDiEnumDeviceInterfaces(
            deviceInfoSet,             // Collection of HID interfaces
            NULL,                      // No specific device restriction
            &hidGuid,                  // Enumerate HID interface class
            index,                     // Current zero-based interface index
            &interfaceData             // Output: receives interface details
        );


        if (!enumerationSuccess)
        {
            errorCode = GetLastError();

            if (errorCode == ERROR_NO_MORE_ITEMS)
            {
                /* Normal completion of enumeration */
                break;
            }

            wprintf(
                L"Interface enumeration failed. Error: %lu\n",
                errorCode
            );

            break;
        }


        /* One interface was successfully discovered */
        stats.totalInterfaces++;


        /* Process this interface and retrieve its details */
        processHIDInterface(
            deviceInfoSet,             // Collection of HID interfaces
            &interfaceData,            // Current interface information
            filterType,                // User-selected device type
            &stats                     // Output: update inventory statistics
        );


        /* Move to the next interface */
        index++;
    }


    /* -----------------------------------------------------
       STEP 5: DISPLAY INVENTORY SUMMARY
       ----------------------------------------------------- */

    wprintf(L"\n\n========== INVENTORY SUMMARY ==========\n");

    wprintf(
        L"Total HID interfaces found : %lu\n",
        stats.totalInterfaces
    );

    wprintf(
        L"Devices displayed          : %lu\n",
        stats.displayedDevices
    );

    wprintf(
        L"Device path failures       : %lu\n",
        stats.pathFailures
    );

    wprintf(
        L"Device open failures       : %lu\n",
        stats.openFailures
    );

    wprintf(
        L"Attribute query failures   : %lu\n",
        stats.attributeFailures
    );


    if (stats.displayedDevices == 0)
    {
        wprintf(L"\nNo matching HID devices found.\n");
    }


    /* -----------------------------------------------------
       STEP 6: DESTROY DEVICE INFORMATION SET
       ----------------------------------------------------- */

    SetupDiDestroyDeviceInfoList(deviceInfoSet);
    // Release the collection created by SetupDiGetClassDevsW()


    wprintf(L"\nHID enumeration completed.\n");

    return 0;
}
