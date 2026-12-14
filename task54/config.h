#ifndef CONFIG_H
#define CONFIG_H

/* Maximum number of characters allowed for a service name */
#define MAX_SERVICE_NAME_LENGTH 256

/* Minimum polling interval allowed in seconds */
#define MIN_POLL_INTERVAL_SECONDS 1

/* Maximum polling interval allowed in seconds */
#define MAX_POLL_INTERVAL_SECONDS 3600

/* Default polling interval in seconds */
#define DEFAULT_POLL_INTERVAL_SECONDS 2

/* Number of milliseconds in one second */
#define MILLISECONDS_PER_SECOND 1000UL

#endif
