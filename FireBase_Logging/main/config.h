
#ifndef CONFIG_H
#define CONFIG_H
#define WIFI_SSID       "IST_NEW"
#define WIFI_PASSWORD   "Togana99@202407"
/*
 * ============================================================
 * PROJECT CONFIGURATION
 * Physical IoT Sensor Hub
 * ============================================================
 *
 * Hardware pins, communication settings and application
 * settings are maintained here instead of hardcoding them
 * throughout the firmware.
 */

/* ==================== I2C CONFIGURATION ==================== */

// I2C controller used to communicate with BME680
#define I2C_PORT                   0

// ESP32 pins connected to BME680
#define I2C_SDA_GPIO               21
#define I2C_SCL_GPIO               22

// I2C communication speed
#define I2C_FREQUENCY_HZ           100000

// Timeout values for I2C operations
#define I2C_PROBE_TIMEOUT_MS       1000
#define I2C_TRANSACTION_TIMEOUT_MS 1000

/* Firebase device account */
#define FIREBASE_DEVICE_EMAIL       "test@gmail.com"
#define FIREBASE_DEVICE_PASSWORD    "123456"

/* Firebase authentication endpoint */
#define FIREBASE_AUTH_URL \
    "https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword"

/* ==================== BME680 CONFIGURATION ==================== */

// BME680 I2C device address
#define BME680_I2C_ADDRESS         0x77

// Expected BME680 chip identification value
#define BME680_EXPECTED_CHIP_ID    0x61


/* ==================== SENSOR CONFIGURATION ==================== */

// Time between periodic sensor readings
#define SENSOR_SAMPLE_INTERVAL_MS  1000

// Temperature threshold for alarm detection
#define TEMPERATURE_THRESHOLD_C    30.0f


/* ==================== UART CONFIGURATION ==================== */

// Serial communication speed
#define UART_BAUD_RATE             115200

// Maximum command length received from PC

// Maximum time allowed for one BME680 measurement
#define BME680_MEASUREMENT_TIMEOUT_MS  1000

// Delay between measurement-status checks
#define BME680_STATUS_POLL_INTERVAL_MS 10


/* ==================== TELEMETRY QUEUES ==================== */

#define UART_TELEMETRY_QUEUE_LENGTH     10
#define FIREBASE_TELEMETRY_QUEUE_LENGTH 20



/* ==================== UART CONFIGURATION ==================== */

#define UART_PORT                   UART_NUM_0
#define UART_TX_GPIO                1
#define UART_RX_GPIO                3
#define UART_BAUD_RATE              115200

#define UART_RX_BUFFER_SIZE         512
#define UART_TX_BUFFER_SIZE         512
#define UART_COMMAND_BUFFER_SIZE    64
#define UART_TASK_STACK_SIZE        4096
#define UART_TASK_PRIORITY          5


#endif
