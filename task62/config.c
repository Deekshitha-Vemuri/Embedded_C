
#include "config.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Removes whitespace from the beginning and end of a string. */
static char *trim_whitespace(char *text)
{
    char *end;

    /* Skip leading whitespace. */
    while (*text != '\0' && isspace((unsigned char)*text))
    {
        text++;
    }

    /* Return if the string contains only whitespace. */
    if (*text == '\0')
    {
        return text;
    }

    /* Find the last character. */
    end = text + strlen(text) - 1;

    /* Remove trailing whitespace. */
    while (end > text && isspace((unsigned char)*end))
    {
        end--;
    }

    end[1] = '\0';

    return text;
}

/* Converts text into an unsigned integer within the given range. */
static int parse_unsigned_value(
    const char *text,
    unsigned int min_value,
    unsigned int max_value,
    unsigned int *result)
{
    char *endptr;
    unsigned long value;

    if (text == NULL || result == NULL ||
        *text == '\0' || *text == '-')
    {
        return 0;
    }

    errno = 0;

    value = strtoul(text, &endptr, 10);

    /* Check conversion errors and unexpected characters. */
    if (errno == ERANGE || endptr == text || *endptr != '\0')
    {
        return 0;
    }

    /* Check the permitted range. */
    if (value < min_value || value > max_value)
    {
        return 0;
    }

    *result = (unsigned int)value;

    return 1;
}

/* Converts text into a finite floating-point value within a range. */
static int parse_float_value(
    const char *text,
    float min_value,
    float max_value,
    float *result)
{
    char *endptr;
    float value;

    if (text == NULL || result == NULL || *text == '\0')
    {
        return 0;
    }

    errno = 0;

    value = strtof(text, &endptr);

    /* Check conversion errors and unexpected characters. */
    if (errno == ERANGE || endptr == text || *endptr != '\0')
    {
        return 0;
    }

    /* Reject NAN and infinity. */
    if (!isfinite(value))
    {
        return 0;
    }

    /* Check the permitted range. */
    if (value < min_value || value > max_value)
    {
        return 0;
    }

    *result = value;

    return 1;
}

/* Loads, parses and validates all required configuration settings. */
int config_load(const char *filename, HubConfig *config)
{
    FILE *file;
    HubConfig loaded = {0};

    unsigned int seen = 0;
    unsigned int line_number = 0;

    char line[256];

    /* Flags used to track the settings already read. */
    enum
    {
        FIELD_INTERVAL   = 1u << 0,
        FIELD_THRESHOLD  = 1u << 1,
        FIELD_QUEUE      = 1u << 2,
        FIELD_IP         = 1u << 3,
        FIELD_PORT       = 1u << 4,
        ALL_FIELDS       = (1u << 5) - 1u
    };

    if (filename == NULL || config == NULL)
    {
        fprintf(stderr, "Invalid configuration arguments.\n");
        return 0;
    }

    /* Open the configuration file for reading. */
    file = fopen(filename, "r");

    if (file == NULL)
    {
        perror("Unable to open configuration file");
        return 0;
    }

    /* Read the configuration file one line at a time. */
    while (fgets(line, sizeof(line), file) != NULL)
    {
        char *entry;
        char *separator;
        char *key;
        char *value;

        line_number++;

        /* Reject configuration lines that exceed the buffer. */
        if (strchr(line, '\n') == NULL)
        {
            int next_char = fgetc(file);

            if (next_char != '\n' && next_char != EOF)
            {
                while (next_char != '\n' && next_char != EOF)
                {
                    next_char = fgetc(file);
                }

                fprintf(stderr,
                    "Config error at line %u: line is too long.\n",
                    line_number);

                goto cleanup;
            }
        }

        /* Remove leading and trailing whitespace. */
        entry = trim_whitespace(line);

        /* Ignore blank lines and full-line comments. */
        if (*entry == '\0' || *entry == '#')
        {
            continue;
        }

        /* Find the key-value separator. */
        separator = strchr(entry, '=');

        if (separator == NULL ||
            strchr(separator + 1, '=') != NULL)
        {
            fprintf(stderr,
                "Config error at line %u: invalid key-value format.\n",
                line_number);

            goto cleanup;
        }

        /* Separate the key and value. */
        *separator = '\0';

        key = trim_whitespace(entry);
        value = trim_whitespace(separator + 1);

        if (*key == '\0' || *value == '\0')
        {
            fprintf(stderr,
                "Config error at line %u: empty key or value.\n",
                line_number);

            goto cleanup;
        }

        /* Process the sampling interval. */
        if (strcmp(key, "sampling_interval_ms") == 0)
        {
            if ((seen & FIELD_INTERVAL) != 0)
            {
                fprintf(stderr, "Duplicate setting: %s\n", key);
                goto cleanup;
            }

            if (!parse_unsigned_value(
                    value, 100, 60000,
                    &loaded.sampling_interval_ms))
            {
                fprintf(stderr,
                    "Invalid sampling interval at line %u.\n",
                    line_number);

                goto cleanup;
            }

            seen |= FIELD_INTERVAL;
        }

        /* Process the temperature threshold. */
        else if (strcmp(key, "temperature_threshold") == 0)
        {
            if ((seen & FIELD_THRESHOLD) != 0)
            {
                fprintf(stderr, "Duplicate setting: %s\n", key);
                goto cleanup;
            }

            if (!parse_float_value(
                    value, -40.0f, 125.0f,
                    &loaded.temperature_threshold))
            {
                fprintf(stderr,
                    "Invalid temperature threshold at line %u.\n",
                    line_number);

                goto cleanup;
            }

            seen |= FIELD_THRESHOLD;
        }

        /* Process the queue capacity. */
        else if (strcmp(key, "queue_capacity") == 0)
        {
            if ((seen & FIELD_QUEUE) != 0)
            {
                fprintf(stderr, "Duplicate setting: %s\n", key);
                goto cleanup;
            }

            if (!parse_unsigned_value(
                    value, 1, 1024,
                    &loaded.queue_capacity))
            {
                fprintf(stderr,
                    "Invalid queue capacity at line %u.\n",
                    line_number);

                goto cleanup;
            }

            seen |= FIELD_QUEUE;
        }

        /* Process the target IP address. */
        else if (strcmp(key, "target_ip") == 0)
        {
            size_t ip_length;

            if ((seen & FIELD_IP) != 0)
            {
                fprintf(stderr, "Duplicate setting: %s\n", key);
                goto cleanup;
            }

            ip_length = strlen(value);

            if (ip_length >= sizeof(loaded.target_ip))
            {
                fprintf(stderr, "Target IP address is too long.\n");
                goto cleanup;
            }

            memcpy(loaded.target_ip, value, ip_length + 1);

            seen |= FIELD_IP;
        }

        /* Process the TCP port. */
        else if (strcmp(key, "target_port") == 0)
        {
            unsigned int port_value;

            if ((seen & FIELD_PORT) != 0)
            {
                fprintf(stderr, "Duplicate setting: %s\n", key);
                goto cleanup;
            }

            if (!parse_unsigned_value(
                    value, 1, 65535, &port_value))
            {
                fprintf(stderr,
                    "Invalid TCP port at line %u.\n",
                    line_number);

                goto cleanup;
            }

            loaded.target_port = (unsigned short)port_value;

            seen |= FIELD_PORT;
        }

        /* Reject unknown configuration settings. */
        else
        {
            fprintf(stderr,
                "Config error at line %u: unknown setting '%s'.\n",
                line_number, key);

            goto cleanup;
        }
    }

    /* Check whether reading the file failed. */
    if (ferror(file))
    {
        fprintf(stderr, "Error while reading configuration file.\n");
        goto cleanup;
    }

    /* Check whether all five required settings were provided. */
    if (seen != ALL_FIELDS)
    {
        if (!(seen & FIELD_INTERVAL))
            fprintf(stderr, "Missing setting: sampling_interval_ms\n");

        if (!(seen & FIELD_THRESHOLD))
            fprintf(stderr, "Missing setting: temperature_threshold\n");

        if (!(seen & FIELD_QUEUE))
            fprintf(stderr, "Missing setting: queue_capacity\n");

        if (!(seen & FIELD_IP))
            fprintf(stderr, "Missing setting: target_ip\n");

        if (!(seen & FIELD_PORT))
            fprintf(stderr, "Missing setting: target_port\n");

        goto cleanup;
    }

    /* Close the file before accepting the configuration. */
    if (fclose(file) != 0)
    {
        fprintf(stderr, "Unable to close configuration file.\n");
        return 0;
    }

    /* Update the caller's structure only after complete success. */
    *config = loaded;

    return 1;

cleanup:

    /* Release the file even when an error occurs. */
    fclose(file);

    return 0;
}
