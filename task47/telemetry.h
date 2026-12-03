
/*
    File: telemetry.h

    Build commands:
        cl /nologo /W4 /TC writer.c /Fe:writer.exe
        cl /nologo /W4 /TC reader.c /Fe:reader.exe

    This file contains common definitions used by
    both writer.c and reader.c.
*/

#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdint.h>

/* -------------------------------------------------
   1. Shared object names
   ------------------------------------------------- */

#define SHARED_MEMORY_NAME L"Local\\TelemetrySharedMemory"
#define MUTEX_NAME         L"Local\\TelemetryMutex"


/* -------------------------------------------------
   2. Telemetry configuration
   ------------------------------------------------- */

#define TELEMETRY_VERSION  1

#define UPDATE_INTERVAL_MS 1000
#define READER_INTERVAL_MS 500


/* -------------------------------------------------
   3. Shared memory structure
   ------------------------------------------------- */

typedef struct
{
    uint32_t version;           // Structure version
    uint32_t sequence;          // Number of updates
    int32_t temperatureCenti;   // Temperature multiplied by 100
    uint32_t isValid;           // 1 = valid, 0 = invalid

} TelemetryData;


#endif
