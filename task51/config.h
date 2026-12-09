
#ifndef CONFIG_H
#define CONFIG_H

/* MQTT Broker Configuration */
#define MQTT_BROKER_URI       "tcp://localhost:1883"
#define MQTT_CLIENT_ID        "Task51_SensorPublisher"

/* MQTT Topic Configuration */
#define MQTT_TOPIC_1          "task51/sensor1"
#define MQTT_TOPIC_2          "task51/sensor2"

/* MQTT Communication Configuration */
#define MQTT_QOS              1
#define MQTT_RETAINED          0

/* Publishing Interval */
#define PUBLISH_INTERVAL_MS   5000U

#endif
