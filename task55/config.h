
#ifndef CONFIG_H
#define CONFIG_H

/* Default performance counter path. */
#define COUNTER_PATH L"\\Processor(_Total)\\% Processor Time"

/* Supported performance counter paths. */
#define CPU_COUNTER_PATH \
    L"\\Processor(_Total)\\% Processor Time"

#define MEMORY_COUNTER_PATH \
    L"\\Memory\\Available Bytes"

#define DISK_READ_COUNTER_PATH \
    L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec"

/* Maximum number of characters in a counter path. */
#define COUNTER_PATH_MAX 512

/* Default sampling interval in milliseconds. */
#define SAMPLE_INTERVAL_MS 2000

/* Minimum sampling interval in milliseconds. */
#define MIN_SAMPLE_INTERVAL_MS 1000

/* Numeric format used to retrieve counter values. */
#define COUNTER_FORMAT PDH_FMT_DOUBLE

/* Number of bytes in one mebibyte (MiB). */
#define BYTES_PER_MB (1024.0 * 1024.0)

#endif
