
#ifndef BME680_REGS_H
#define BME680_REGS_H

#include <stdint.h>

/*
 * ============================================================
 * BME680 REGISTER DEFINITIONS
 * ============================================================
 *
 * This file contains hardware-defined register addresses,
 * register bit positions and calibration memory locations.
 *
 * These values come from the BME680 register map.
 */


/* ==================== IDENTIFICATION ==================== */

// Chip identification register
#define BME680_REG_CHIP_ID             0xD0

// Expected chip ID for BME680
#define BME680_CHIP_ID                 0x61


/* ==================== CALIBRATION REGISTERS ==================== */

// First calibration memory block
#define BME680_REG_CALIB_ADDR1         0x89
#define BME680_CALIB_ADDR1_LENGTH      25

// Second calibration memory block
#define BME680_REG_CALIB_ADDR2         0xE1
#define BME680_CALIB_ADDR2_LENGTH      16


/* ==================== SENSOR CONTROL ==================== */

// Humidity oversampling configuration register
#define BME680_REG_CTRL_HUM            0x72

// Temperature, pressure and operating mode register
#define BME680_REG_CTRL_MEAS           0x74


/* ==================== MEASUREMENT STATUS ==================== */

// Measurement status register
#define BME680_REG_MEAS_STATUS         0x1D

// Bit position indicating whether measurement is running
#define BME680_STATUS_MEASURING_BIT    5

// Bit position indicating new measurement data is available
#define BME680_STATUS_NEW_DATA_BIT     7


/* ==================== RAW MEASUREMENT DATA ==================== */

// Starting address of Field Data 0
#define BME680_REG_FIELD0              0x1F

// Number of consecutive bytes read for pressure,
// temperature and humidity
#define BME680_RAW_DATA_LENGTH         8
// Humidity oversampling: x1
#define BME680_CTRL_HUM_OSRS_X1       0x01

// Temperature x1, pressure x1, forced mode
#define BME680_CTRL_MEAS_SETTINGS     0x25

// Starting address of Field Data 0
#define BME680_REG_FIELD0              0x1F

// Number of bytes containing pressure, temperature and humidity
#define BME680_RAW_DATA_LENGTH         8
#endif
