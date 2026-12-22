#ifndef CONFIG_H
#define CONFIG_H

/* Maximum size for an IPv4 address string, including '\0'. */
#define CONFIG_IP_ADDRESS_SIZE 16

/* Stores all configuration settings of the sensor hub. */
typedef struct
{
    unsigned int sampling_interval_ms;
    float temperature_threshold;
    unsigned int queue_capacity;

    char target_ip[CONFIG_IP_ADDRESS_SIZE];
    unsigned short target_port;

} HubConfig;

/* Loads and validates configuration from a file. */
int config_load(const char *filename, HubConfig *config);

#endif