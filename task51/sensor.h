
#ifndef SENSOR_H
#define SENSOR_H

/* Structure representing one sensor reading */
typedef struct
{
    unsigned int sensor_id;
    float value;
    unsigned long sequence;

} SensorReading;

/* Generate a simulated reading for the specified sensor */
int Sensor_GenerateReading(unsigned int sensor_id,
                           SensorReading *reading);

#endif
