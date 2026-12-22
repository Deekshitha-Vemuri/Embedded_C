
#include "sensor.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

/* Generates the simulated temperature using a repeating pattern. */
static float simulate_temperature(uint64_t sample_count)
{
    static const float temperatures[] =
    {
        27.5f, 28.2f, 29.4f,
        31.2f, 32.5f, 28.9f
    };

    size_t count = sizeof(temperatures) / sizeof(temperatures[0]);

    size_t index = (size_t)(sample_count % count);

    return temperatures[index];
}

/* Generates a simulated battery percentage. */
static float simulate_battery(uint64_t sample_count)
{
    uint64_t battery_step = sample_count % 101u;

    return 100.0f - ((float)battery_step * 0.2f);
}

/* Initializes the sensor simulator. */
int sensor_simulator_init(SensorSimulator *simulator)
{
    if (simulator == NULL)
    {
        return 0;
    }

    simulator->sample_count = 0;

    return 1;
}

/* Generates one complete sensor sample. */
int sensor_generate_sample(
    SensorSimulator *simulator,
    float temperature_threshold,
    SensorSample *sample)
{
    struct timespec now;

    SensorSample generated = {0};

    if (simulator == NULL || sample == NULL ||
        !isfinite(temperature_threshold))
    {
        return 0;
    }

    /* Prevent sequence number overflow. */
    if (simulator->sample_count == UINT64_MAX)
    {
        return 0;
    }

    /* Get the current UTC time. */
    if (timespec_get(&now, TIME_UTC) != TIME_UTC)
    {
        return 0;
    }

    /* Generate the sensor readings. */
    generated.sequence_number = simulator->sample_count + 1;

    generated.temperature_c =
        simulate_temperature(simulator->sample_count);

    generated.battery_percent =
        simulate_battery(simulator->sample_count);

    /* Record the sample generation time in milliseconds. */
    generated.timestamp_ms =
        ((uint64_t)now.tv_sec * UINT64_C(1000)) +
        ((uint64_t)now.tv_nsec / UINT64_C(1000000));

    /* Check whether the temperature exceeds the threshold. */
    generated.alarm_active =
        (generated.temperature_c > temperature_threshold);

    /* Update the output and simulator state after success. */
    *sample = generated;

    simulator->sample_count++;

    return 1;
}
