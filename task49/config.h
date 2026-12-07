
#ifndef CONFIG_H
#define CONFIG_H

// UDP destination settings
#define SERVER_IP          "127.0.0.1"
#define SERVER_PORT        9001

// Telemetry packet settings
#define PACKET_SIZE        8

// Sender settings
#define TOTAL_PACKETS      10
#define SEND_INTERVAL_MS   1000

// Allowed temperature range (in tenths of a degree)
#define MIN_TEMPERATURE    (-500)
#define MAX_TEMPERATURE    1500

#endif
