
#ifndef BME680_H
#define BME680_H

#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"

/*
 * ============================================================
 * BME680 SENSOR INTERFACE
 * ============================================================
 *
 * This header contains:
 * 1. Sensor calibration data structure
 * 2. Raw measurement data structure
 * 3. Public BME680 function declarations
 */


/* ==================== CALIBRATION DATA ==================== */

/*
 * Stores factory calibration coefficients read from
 * the BME680 calibration registers.
 *
 * These values are used by the compensation algorithms
 * to convert raw ADC values into actual measurements.
 */

typedef struct
{
    // Temperature calibration
    uint16_t par_t1;
    int16_t  par_t2;
    int8_t   par_t3;

    // Pressure calibration
    uint16_t par_p1;
    int16_t  par_p2;
    int8_t   par_p3;
    int16_t  par_p4;
    int16_t  par_p5;
    int8_t   par_p6;
    int8_t   par_p7;
    int16_t  par_p8;
    int16_t  par_p9;
    uint8_t  par_p10;

    // Humidity calibration
    uint16_t par_h1;
    uint16_t par_h2;
    int8_t   par_h3;
    int8_t   par_h4;
    int8_t   par_h5;
    uint8_t  par_h6;
    int8_t   par_h7;

} bme680_calib_data_t;
typedef struct
{
    uint32_t pressure;
    uint32_t temperature;
    uint16_t humidity;

} bme680_raw_data_t;
/* ==================== COMPENSATED SENSOR DATA ==================== */

typedef struct
{
    int16_t temperature_centi_c;
    uint32_t pressure_pa;
    uint32_t humidity_milli_percent;

} bme680_sensor_data_t;

/* ==================== RAW SENSOR DATA ==================== */

/*
 * Stores unprocessed ADC measurements read from
 * the BME680 measurement registers.
 */



/* ==================== PUBLIC FUNCTIONS ==================== */

// Initialize I2C and configure the BME680 device handle
esp_err_t bme680_init(void);

// Check whether a device responds at the configured I2C address
esp_err_t bme680_detect(void);

// Read the BME680 chip identification register
esp_err_t bme680_read_chip_id(uint8_t *chip_id);

// Read multiple consecutive BME680 registers
esp_err_t bme680_read_registers(
    uint8_t start_register,
    uint8_t *buffer,
    size_t length
);

// Read and decode factory calibration coefficients
esp_err_t bme680_read_calibration_data(void);

// Write a value into a BME680 register
esp_err_t bme680_write_register(
    uint8_t register_address,
    uint8_t value
);

// Configure sensor oversampling and measurement mode
esp_err_t bme680_configure_sensor(void);

// Wait until the sensor measurement is complete
esp_err_t bme680_wait_for_measurement(void);

// Read raw pressure, temperature and humidity ADC values
esp_err_t bme680_read_raw_data(bme680_raw_data_t *raw_data);

// Copy the stored factory calibration coefficients
esp_err_t bme680_get_calibration_data(
    bme680_calib_data_t *calib
);
// Read and return compensated sensor measurements
esp_err_t bme680_read_sensor(bme680_sensor_data_t *sensor_data);
#endif
