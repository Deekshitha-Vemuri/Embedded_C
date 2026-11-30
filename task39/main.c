
/*
    Build command (run in MSVC Developer Command Prompt):

    cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe /link Setupapi.lib

*/

#include <windows.h>
#include <setupapi.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <wchar.h>
#include <wctype.h>

#pragma comment(lib, "Setupapi.lib")

#define VID_LENGTH 4
int getUserInput(int *mode, WCHAR vid[]);
BOOL isValidVID(const char *input);
BYTE *getDeviceProperty(
    HDEVINFO deviceInfoSet,
    SP_DEVINFO_DATA *deviceInfoData,
    DWORD property,
    DWORD *propertyType,
    DWORD *bufferSize
);
BOOL matchesVID(BYTE *hardwareBuffer, DWORD bufferSize, const WCHAR vid[]);
void printHardwareIDs(BYTE *hardwareBuffer, DWORD bufferSize);


// ---------------------------------------------------------
// Read the user's menu choice and optional VID
// ---------------------------------------------------------

int getUserInput(int *mode, WCHAR vid[])
{
    char input[32] = { 0 };

    wprintf(L"\n========== USB DEVICE ENUMERATOR ==========\n");
    wprintf(L"1. List all USB devices\n");
    wprintf(L"2. Filter using Vendor ID (VID)\n");
    wprintf(L"===========================================\n");

    wprintf(L"Enter your choice: ");

    if (fgets(input, sizeof(input), stdin) == NULL)
    {
        wprintf(L"Error reading your choice.\n");
        return 0;
    }

    // Remove the newline character from the input.
    input[strcspn(input, "\r\n")] = '\0';

    if (strcmp(input, "1") == 0)
    {
        *mode = 1;
        return 1;
    }
    else if (strcmp(input, "2") == 0)
    {
        *mode = 2;
    }
    else
    {
        wprintf(L"Invalid choice. Please enter 1 or 2.\n");
        return 0;
    }

    // Ask for VID only when the user selects filtering mode.
    wprintf(L"Enter Vendor ID (4 hexadecimal digits): ");

    if (fgets(input, sizeof(input), stdin) == NULL)
    {
        wprintf(L"Error reading Vendor ID.\n");
        return 0;
    }

    input[strcspn(input, "\r\n")] = '\0';

    if (!isValidVID(input))
    {
        wprintf(L"Invalid VID. Enter exactly 4 hexadecimal digits.\n");
        return 0;
    }

    // Convert the four ASCII hexadecimal characters into WCHAR.
    for (int i = 0; i < VID_LENGTH; i++)
    {
        vid[i] = (WCHAR)towupper((wint_t)(unsigned char)input[i]);
    }

    vid[VID_LENGTH] = L'\0';

    return 1;
}


// ---------------------------------------------------------
// Check whether the VID contains exactly four hex digits
// ---------------------------------------------------------

BOOL isValidVID(const char *input)
{
    if (strlen(input) != VID_LENGTH)
    {
        return FALSE;
    }

    for (int i = 0; i < VID_LENGTH; i++)
    {
        // Only hexadecimal characters are accepted.
        if (!isxdigit((unsigned char)input[i]))
        {
            return FALSE;
        }
    }

    return TRUE;
}


// ---------------------------------------------------------
// Retrieve a device property using a dynamically sized buffer
// ---------------------------------------------------------

BYTE *getDeviceProperty(
    HDEVINFO deviceInfoSet,
    SP_DEVINFO_DATA *deviceInfoData,
    DWORD property,
    DWORD *propertyType,
    DWORD *bufferSize)
{
    DWORD requiredSize = 0;
    DWORD dataType = 0;

    // First call: ask Windows how much memory the property needs.
    BOOL result = SetupDiGetDeviceRegistryPropertyW(
        deviceInfoSet, 
        deviceInfoData,
        property,
        &dataType,
        NULL,
        0,
        &requiredSize
    );

    // ERROR_INSUFFICIENT_BUFFER is expected during this size check.
    if (!result)
    {
        DWORD errorCode = GetLastError();

        if (errorCode != ERROR_INSUFFICIENT_BUFFER || requiredSize == 0)
        {
            return NULL;
        }
    }

    // Allocate enough memory for the property and extra null characters.
    BYTE *buffer = (BYTE *)calloc(
        1,
        (size_t)requiredSize + (2 * sizeof(WCHAR))
    );

    if (buffer == NULL)
    {
        wprintf(L"Memory allocation failed.\n");
        return NULL;
    }

    // Second call: retrieve the actual property into the allocated buffer.
    result = SetupDiGetDeviceRegistryPropertyW(
        deviceInfoSet,
        deviceInfoData,
        property,
        &dataType,
        buffer,
        requiredSize,
        &requiredSize
    );

    if (!result)
    {
        free(buffer);
        return NULL;
    }

    *propertyType = dataType;
    *bufferSize = requiredSize;

    return buffer;
}


// ---------------------------------------------------------
// Check whether any hardware ID contains the requested VID
// ---------------------------------------------------------

BOOL matchesVID(BYTE *hardwareBuffer, DWORD bufferSize, const WCHAR vid[])
{
    if (hardwareBuffer == NULL || bufferSize < sizeof(WCHAR))
    {
        return FALSE;
    }

    // Hardware IDs are stored as a list of wide strings.
    // Example: USB\VID_10C4&PID_EA60

    WCHAR searchPattern[VID_LENGTH + 5] = L"VID_";

    wcscpy_s(
        searchPattern + 4,
        VID_LENGTH + 1,
        vid
    );

    WCHAR *currentID = (WCHAR *)hardwareBuffer;

    size_t remainingChars = bufferSize / sizeof(WCHAR);

    while (remainingChars > 0 && *currentID != L'\0')
    {
        // Search for VID_XXXX in the current hardware ID.
        if (wcsstr(currentID, searchPattern) != NULL)
        {
            return TRUE;
        }

        // Find the end of the current string safely.
        WCHAR *end = (WCHAR *)wmemchr(
            currentID,
            L'\0',
            remainingChars
        );

        if (end == NULL)
        {
            break;
        }

        // Move to the next hardware ID in the list.
        size_t charactersUsed = (size_t)(end - currentID) + 1;

        currentID += charactersUsed;
        remainingChars -= charactersUsed;
    }

    return FALSE;
}


// ---------------------------------------------------------
// Print all hardware IDs belonging to a device
// ---------------------------------------------------------

void printHardwareIDs(BYTE *hardwareBuffer, DWORD bufferSize)
{
    if (hardwareBuffer == NULL || bufferSize < sizeof(WCHAR))
    {
        wprintf(L"Hardware IDs  : Unavailable\n");
        return;
    }

    // Hardware IDs use REG_MULTI_SZ, which contains multiple strings.
    WCHAR *currentID = (WCHAR *)hardwareBuffer;

    size_t remainingChars = bufferSize / sizeof(WCHAR);
    int idCount = 0;

    while (remainingChars > 0 && *currentID != L'\0')
    {
        WCHAR *end = (WCHAR *)wmemchr(
            currentID,
            L'\0',
            remainingChars
        );

        if (end == NULL)
        {
            break;
        }

        wprintf(L"Hardware ID   : %ls\n", currentID);
        idCount++;

        // Move to the next hardware ID.
        size_t charactersUsed = (size_t)(end - currentID) + 1;

        currentID += charactersUsed;
        remainingChars -= charactersUsed;
    }

    if (idCount == 0)
    {
        wprintf(L"Hardware IDs  : Unavailable\n");
    }
}


// ---------------------------------------------------------
// Main function
// ---------------------------------------------------------

int main(void)
{
    int mode = 0;

    // Store the VID in wide-character format.
    WCHAR vid[VID_LENGTH + 1] = { 0 };

    // Read the user's choice before starting enumeration.
    if (!getUserInput(&mode, vid))
    {
        return 1;
    }

    if (mode == 1)
    {
        wprintf(L"\nListing all present USB devices...\n");
    }
    else if (mode == 2)
    {
        wprintf(L"\nFiltering devices with VID: %ls\n", vid);
    }

    // Create a device information set containing currently present
    // devices under the USB enumerator, across all setup classes.
    HDEVINFO deviceInfoSet = SetupDiGetClassDevsW(
        NULL,
        L"USB",
        NULL,
        DIGCF_PRESENT | DIGCF_ALLCLASSES
    );

    if (deviceInfoSet == INVALID_HANDLE_VALUE)
    {
        DWORD errorCode = GetLastError();

        wprintf(
            L"Failed to create device information set. Error: %lu\n",
            (unsigned long)errorCode
        );

        return 1;
    }

    DWORD index = 0;
    DWORD displayedCount = 0;

    // Enumerate device information elements one by one.
    while (TRUE)
    {
        SP_DEVINFO_DATA deviceInfoData = { 0 };

        // Windows requires the structure size before enumeration.
        deviceInfoData.cbSize = sizeof(SP_DEVINFO_DATA);

        BOOL result = SetupDiEnumDeviceInfo(
            deviceInfoSet,
            index,
            &deviceInfoData
        );

        if (!result)
        {
            DWORD errorCode = GetLastError();

            // This means Windows has no more devices to enumerate.
            if (errorCode == ERROR_NO_MORE_ITEMS)
            {
                break;
            }

            wprintf(
                L"Device enumeration failed. Error: %lu\n",
                (unsigned long)errorCode
            );

            break;
        }
        // Wait for one second before processing the next device.
        Sleep(1000);

        // Retrieve the device friendly name.
        DWORD friendlyNameType = 0;
        DWORD friendlyNameSize = 0;

        BYTE *friendlyNameBuffer = getDeviceProperty(
            deviceInfoSet,
            &deviceInfoData,
            SPDRP_FRIENDLYNAME,
            &friendlyNameType,
            &friendlyNameSize
        );

        // If friendly name is unavailable, try the device description.
        if (friendlyNameBuffer == NULL)
        {
            friendlyNameBuffer = getDeviceProperty(
                deviceInfoSet,
                &deviceInfoData,
                SPDRP_DEVICEDESC,
                &friendlyNameType,
                &friendlyNameSize
            );
        }

        // Retrieve the hardware IDs.
        DWORD hardwareIDType = 0;
        DWORD hardwareIDSize = 0;

        BYTE *hardwareIDBuffer = getDeviceProperty(
            deviceInfoSet,
            &deviceInfoData,
            SPDRP_HARDWAREID,
            &hardwareIDType,
            &hardwareIDSize
        );

        // Only interpret the hardware ID buffer if it is REG_MULTI_SZ.
        if (hardwareIDBuffer != NULL && hardwareIDType != REG_MULTI_SZ)
        {
            free(hardwareIDBuffer);
            hardwareIDBuffer = NULL;
            hardwareIDSize = 0;
        }

        BOOL shouldDisplay = FALSE;

        // Mode 1: display every enumerated device.
        if (mode == 1)
        {
            shouldDisplay = TRUE;
        }
        // Mode 2: display only devices matching the requested VID.
        else if (mode == 2)
        {
            if (hardwareIDBuffer != NULL &&
                matchesVID(hardwareIDBuffer, hardwareIDSize, vid))
            {
                shouldDisplay = TRUE;
            }
        }

        if (shouldDisplay)
        {
            displayedCount++;

            wprintf(L"\n-------------------------------------------\n");
            wprintf(L"Device %lu\n", (unsigned long)displayedCount);
            wprintf(L"-------------------------------------------\n");

            // Check that the friendly name contains a valid string.
            if (friendlyNameBuffer != NULL &&
                friendlyNameType == REG_SZ)
            {
                wprintf(
                    L"Friendly Name : %ls\n",
                    (WCHAR *)friendlyNameBuffer
                );
            }
            else
            {
                wprintf(L"Friendly Name : Unavailable\n");
            }

            printHardwareIDs(hardwareIDBuffer, hardwareIDSize);
        }

        // Release memory allocated for this device's properties.
        free(friendlyNameBuffer);
        free(hardwareIDBuffer);

        index++;
    }

    wprintf(L"\n===========================================\n");

    if (displayedCount == 0)
    {
        if (mode == 1)
        {
            wprintf(L"No USB devices were found.\n");
        }
        else
        {
            wprintf(L"No USB devices found with VID: %ls\n", vid);
        }
    }
    else
    {
        wprintf(
            L"Total devices displayed: %lu\n",
            (unsigned long)displayedCount
        );
    }

    wprintf(L"===========================================\n");

    // Destroy the device information set after enumeration is complete.
    if (!SetupDiDestroyDeviceInfoList(deviceInfoSet))
    {
        DWORD errorCode = GetLastError();

        wprintf(
            L"Failed to destroy device information set. Error: %lu\n",
            (unsigned long)errorCode
        );
    }

    return 0;
}
