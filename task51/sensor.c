
/*
    Task 51 - MQTT Sensor Publisher

    Compile:
    cl /nologo /std:c17 /W4 /c sensor.c
*/

#include <stdio.h>
#include <stdlib.h>

#include "sensor.h"

/* Maintain an independent sequence number for each sensor */
static unsigned long sensor1_sequence = 0;
static unsigned long sensor2_sequence = 0;

/* Generate a simulated reading */
int Sensor_GenerateReading(unsigned int sensor_id,
                           SensorReading *reading)
{
    /* Validate the structure pointer */
    if (reading == NULL)
    {
        return 0;
    }

    /* Generate a reading for Sensor 1 */
    if (sensor_id == 1)
    {
        reading->sensor_id = sensor_id;

        /* Simulated value between 20.0 and 30.0 */
        reading->value = 20.0f +
                         ((float)rand() / RAND_MAX) * 10.0f;

        reading->sequence = ++sensor1_sequence;
    }

    /* Generate a reading for Sensor 2 */
    else if (sensor_id == 2)
    {
        reading->sensor_id = sensor_id;

        /* Simulated value between 50.0 and 70.0 */
        reading->value = 50.0f +
                         ((float)rand() / RAND_MAX) * 20.0f;

        reading->sequence = ++sensor2_sequence;
    }

    /* Reject unsupported sensor IDs */
    else
    {
        return 0;
    }

    return 1;
}
