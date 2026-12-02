
/*
    Task 43: Screen Resolution and DPI Detector

    MSVC Build Command:
    cl /nologo /W4 /std:c17 /TC main.c /Fe:main.exe /link user32.lib shcore.lib

    Usage:
    main.exe primary
    main.exe all

    If no argument is provided, the program displays the primary monitor.
*/

#define _WIN32_WINNT 0x0A00

#include <windows.h>
#include <shellscalingapi.h>
#include <stdio.h>
#include <string.h>


// This enum defines which monitors the user wants to display.
typedef enum
{
    SELECT_PRIMARY,
    SELECT_ALL
} MonitorSelection;


// This structure stores information shared between main() and the callback.
typedef struct
{
    MonitorSelection selection;  // Stores primary or all monitor selection
    int monitorCount;            // Counts the monitors whose information was printed
} MonitorContext;


// Windows calls this function once for every monitor it enumerates.
BOOL CALLBACK MonitorEnumProc(
    HMONITOR hMonitor,       // Handle identifying the current monitor
    HDC hdcMonitor,          // Device context of the current monitor
    LPRECT lprcMonitor,      // Pointer to the monitor rectangle
    LPARAM dwData            // Extra data passed from EnumDisplayMonitors()
)
{
    // Convert the received LPARAM value back into our MonitorContext pointer.
    MonitorContext *context = (MonitorContext *)dwData;

    // Create a structure to receive information about the current monitor.
    MONITORINFO monitorInfo = { 0 };

    // Tell Windows the size of the structure before it fills the information.
    monitorInfo.cbSize = sizeof(MONITORINFO);


    // Retrieve the monitor's coordinates and primary-monitor status.
    if (!GetMonitorInfo(
            hMonitor,          // Handle of the monitor we want information about
            &monitorInfo       // Address where Windows should store monitor information
        ))
    {
        printf("Failed to retrieve monitor information. Error: %lu\n",
               GetLastError());

        // Continue enumeration and process the next monitor.
        return TRUE;
    }


    // Check whether the current monitor is the primary monitor.
    BOOL isPrimary = (monitorInfo.dwFlags & MONITORINFOF_PRIMARY) != 0;


    // If the user selected primary, skip monitors that are not primary.
    if (context->selection == SELECT_PRIMARY && !isPrimary)
    {
        return TRUE;
    }


    // Get the monitor's complete screen coordinates.
    LONG left   = monitorInfo.rcMonitor.left;
    LONG top    = monitorInfo.rcMonitor.top;
    LONG right  = monitorInfo.rcMonitor.right;
    LONG bottom = monitorInfo.rcMonitor.bottom;


    // Calculate the monitor's width and height in pixels.
    LONG width  = right - left;
    LONG height = bottom - top;


    // Variables to receive the horizontal and vertical DPI values.
    UINT dpiX = 0;
    UINT dpiY = 0;


    // Request the effective DPI used by Windows for UI scaling.
    HRESULT hr = GetDpiForMonitor(
        hMonitor,              // Handle of the monitor being checked
        MDT_EFFECTIVE_DPI,     // Request effective DPI for Windows UI scaling
        &dpiX,                 // Address where Windows stores horizontal DPI
        &dpiY                  // Address where Windows stores vertical DPI
    );


    // Print the monitor information.
    printf("\n----------------------------------------\n");

    if (isPrimary)
    {
        printf("Monitor: PRIMARY\n");
    }
    else
    {
        printf("Monitor: SECONDARY\n");
    }

    printf("Coordinates: Left=%ld, Top=%ld, Right=%ld, Bottom=%ld\n",
           left, top, right, bottom);

    printf("Resolution: %ld x %ld pixels\n", width, height);


    // Check whether Windows successfully returned the DPI information.
    if (SUCCEEDED(hr))
    {
        // Calculate scaling percentage using 96 DPI as the 100% baseline.
        double scalingX = ((double)dpiX / 96.0) * 100.0;
        double scalingY = ((double)dpiY / 96.0) * 100.0;

        printf("DPI: Horizontal=%u, Vertical=%u\n", dpiX, dpiY);

        printf("Scaling: Horizontal=%.0f%%, Vertical=%.0f%%\n",
               scalingX, scalingY);
    }
    else
    {
        // DPI information is unavailable, but resolution is still displayed.
        printf("DPI: Unavailable (HRESULT: 0x%08lX)\n",
               (unsigned long)hr);

        printf("Scaling: Unavailable\n");
    }

    printf("----------------------------------------\n");


    // Increase the count after successfully printing this monitor's information.
    context->monitorCount++;


    // Return TRUE so Windows continues enumerating the remaining monitors.
    return TRUE;
}


// Program execution starts here.
int main(int argc, char *argv[])
{
    // By default, display information about the primary monitor.
    MonitorContext context = { SELECT_PRIMARY, 0 };


    // Read the user's monitor selection from the command line.
    if (argc > 2)
    {
        printf("Invalid number of arguments.\n");
        printf("Usage: main.exe primary OR main.exe all\n");
        return 1;
    }

    if (argc == 2)
    {
        if (strcmp(argv[1], "primary") == 0)
        {
            context.selection = SELECT_PRIMARY;
        }
        else if (strcmp(argv[1], "all") == 0)
        {
            context.selection = SELECT_ALL;
        }
        else
        {
            printf("Invalid selection: %s\n", argv[1]);
            printf("Use 'primary' or 'all'.\n");
            return 1;
        }
    }


    // Set DPI awareness before performing monitor-related operations.
    if (!SetProcessDpiAwarenessContext(
            DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
        ))
    {
        printf("Failed to set Per-Monitor V2 DPI awareness.\n");
        printf("Windows Error: %lu\n", GetLastError());

        printf("The process may already have a DPI awareness setting.\n");
        return 1;
    }


    printf("Screen Resolution and DPI Detector\n");

    if (context.selection == SELECT_PRIMARY)
    {
        printf("Selection: Primary Monitor\n");
    }
    else
    {
        printf("Selection: All Monitors\n");
    }


    // Enumerate all monitors and call MonitorEnumProc() for each one.
    BOOL result = EnumDisplayMonitors(
        NULL,                       // No device-context restriction
        NULL,                       // No clipping rectangle restriction
        MonitorEnumProc,            // Function Windows calls for each monitor
        (LPARAM)&context            // Pass our shared context to the callback
    );


    // Check whether monitor enumeration itself was successful.
    if (!result)
    {
        printf("\nMonitor enumeration failed. Error: %lu\n",
               GetLastError());

        return 1;
    }


    // Check whether any monitor matched the user's selection.
    if (context.monitorCount == 0)
    {
        printf("\nNo matching monitor information was retrieved.\n");
    }
    else
    {
        printf("\nTotal monitors displayed: %d\n", context.monitorCount);
    }


    // End the program successfully.
    return 0;
}
