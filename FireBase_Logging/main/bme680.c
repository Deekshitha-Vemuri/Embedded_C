
#include <stddef.h>
#include <stdbool.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "bme680_compensation.h"
#include "config.h"
#include "bme680_regs.h"
#include "bme680.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"

// Stores decoded factory calibration coefficients
static bme680_calib_data_t calib_data;

// Tracks whether calibration data has been loaded successfully
static bool calibration_data_loaded = false;


/* ==================== MODULE VARIABLES ==================== */

// Log tag used to identify BME680 messages
static const char *TAG = "BME680";

// Handle representing the ESP32 I2C master bus
static i2c_master_bus_handle_t bus_handle = NULL;

// Handle representing the BME680 device on the I2C bus
static i2c_master_dev_handle_t bme680_handle = NULL;


/* ==================== I2C INITIALIZATION ==================== */

esp_err_t bme680_init(void)
{
    // Prevent accidental initialization more than once
    if (bus_handle != NULL || bme680_handle != NULL)
    {
        ESP_LOGE(TAG, "I2C bus is already initialized");
        return ESP_ERR_INVALID_STATE;
    }

    // Configure the ESP32 I2C master bus
    i2c_master_bus_config_t i2c_config = {
        .i2c_port = I2C_PORT,
        .sda_io_num = I2C_SDA_GPIO,
        .scl_io_num = I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true
    };

    // Create the I2C master bus
    esp_err_t result = i2c_new_master_bus(
        &i2c_config,
        &bus_handle
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "I2C bus initialization failed: %s",
                 esp_err_to_name(result));
        return result;
    }

    ESP_LOGI(TAG, "I2C bus initialized successfully");

    // Configure the BME680 as a device on the I2C bus
    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = BME680_I2C_ADDRESS,
        .scl_speed_hz = I2C_FREQUENCY_HZ
    };

    // Register the BME680 device with the I2C bus
    result = i2c_master_bus_add_device(
        bus_handle,
        &dev_config,
        &bme680_handle
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to add BME680 to I2C bus: %s",
                 esp_err_to_name(result));

        // Release the bus because device registration failed
        i2c_del_master_bus(bus_handle);
        bus_handle = NULL;

        return result;
    }

    ESP_LOGI(TAG, "BME680 device added to I2C bus");

    return ESP_OK;
}


/* ==================== SENSOR DETECTION ==================== */

esp_err_t bme680_detect(void)
{
    // Check whether a device responds at the BME680 I2C address
    esp_err_t result = i2c_master_probe(
        bus_handle,
        BME680_I2C_ADDRESS,
        I2C_PROBE_TIMEOUT_MS
    );

    if (result == ESP_OK)
    {
        ESP_LOGI(TAG, "Device responded at I2C address 0x%02X",
                 BME680_I2C_ADDRESS);
    }
    else
    {
        ESP_LOGE(TAG, "No device responded at address 0x%02X: %s",
                 BME680_I2C_ADDRESS,
                 esp_err_to_name(result));
    }

    return result;
}


/* ==================== REGISTER READING ==================== */

esp_err_t bme680_read_registers(
    uint8_t start_register,
    uint8_t *buffer,
    size_t length
)
{
    // Validate the receive buffer and requested length
    if (buffer == NULL || length == 0)
    {
        ESP_LOGE(TAG, "Invalid register read arguments");
        return ESP_ERR_INVALID_ARG;
    }

    // Ensure the BME680 device has been initialized
    if (bme680_handle == NULL)
    {
        ESP_LOGE(TAG, "BME680 device is not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    // Send the register address and receive the register data
    esp_err_t result = i2c_master_transmit_receive(
        bme680_handle,
        &start_register,
        sizeof(start_register),
        buffer,
        length,
        I2C_TRANSACTION_TIMEOUT_MS
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Register read failed at address 0x%02X: %s",
                 start_register,
                 esp_err_to_name(result));
        return result;
    }

    return ESP_OK;
}


/* ==================== CHIP IDENTIFICATION ==================== */

esp_err_t bme680_read_chip_id(uint8_t *chip_id)
{
    // Validate the output pointer
    if (chip_id == NULL)
    {
        ESP_LOGE(TAG, "Invalid chip ID pointer");
        return ESP_ERR_INVALID_ARG;
    }

    // Read the chip ID register
    esp_err_t result = bme680_read_registers(
        BME680_REG_CHIP_ID,
        chip_id,
        sizeof(*chip_id)
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to read BME680 chip ID");
        return result;
    }

    // Verify that the returned ID matches the BME680
    if (*chip_id != BME680_CHIP_ID)
    {
        ESP_LOGE(TAG, "Unexpected chip ID: 0x%02X", *chip_id);
        return ESP_ERR_NOT_FOUND;
    }

    ESP_LOGI(TAG, "BME680 chip verified. Chip ID: 0x%02X",
             *chip_id);

    return ESP_OK;
}

/* ==================== CALIBRATION DATA DECODING ==================== */

/*
 * Combines raw calibration bytes into the individual
 * factory calibration coefficients.
 *
 * This function is private to bme680.c because other
 * modules only need the final calibration structure.
 */

static void bme680_decode_calibration(
    const uint8_t coeff_arr1[BME680_CALIB_ADDR1_LENGTH],
    const uint8_t coeff_arr2[BME680_CALIB_ADDR2_LENGTH]
)
{
    /* ---------- TEMPERATURE CALIBRATION ---------- */

    // par_t1 is stored in the second calibration block
    calib_data.par_t1 =
        (uint16_t)(((uint16_t)coeff_arr2[9] << 8) |
                    coeff_arr2[8]);

    // par_t2 is stored in the first calibration block
    calib_data.par_t2 =
        (int16_t)(((uint16_t)coeff_arr1[2] << 8) |
                   coeff_arr1[1]);

    calib_data.par_t3 = (int8_t)coeff_arr1[3];


    /* ---------- PRESSURE CALIBRATION ---------- */

    calib_data.par_p1 =
        (uint16_t)(((uint16_t)coeff_arr1[6] << 8) |
                    coeff_arr1[5]);

    calib_data.par_p2 =
        (int16_t)(((uint16_t)coeff_arr1[8] << 8) |
                   coeff_arr1[7]);

    calib_data.par_p3 = (int8_t)coeff_arr1[9];

    calib_data.par_p4 =
        (int16_t)(((uint16_t)coeff_arr1[12] << 8) |
                   coeff_arr1[11]);

    calib_data.par_p5 =
        (int16_t)(((uint16_t)coeff_arr1[14] << 8) |
                   coeff_arr1[13]);

    calib_data.par_p6 = (int8_t)coeff_arr1[16];
    calib_data.par_p7 = (int8_t)coeff_arr1[15];

    calib_data.par_p8 =
        (int16_t)(((uint16_t)coeff_arr1[20] << 8) |
                   coeff_arr1[19]);

    calib_data.par_p9 =
        (int16_t)(((uint16_t)coeff_arr1[22] << 8) |
                   coeff_arr1[21]);

    calib_data.par_p10 = coeff_arr1[23];


    /* ---------- HUMIDITY CALIBRATION ---------- */

    // par_h2 and par_h1 share bits from coeff_arr2[1]
    calib_data.par_h2 =
        (uint16_t)(((uint16_t)coeff_arr2[0] << 4) |
                    (coeff_arr2[1] >> 4));

    calib_data.par_h1 =
        (uint16_t)(((uint16_t)coeff_arr2[2] << 4) |
                    (coeff_arr2[1] & 0x0F));

    calib_data.par_h3 = (int8_t)coeff_arr2[3];
    calib_data.par_h4 = (int8_t)coeff_arr2[4];
    calib_data.par_h5 = (int8_t)coeff_arr2[5];
    calib_data.par_h6 = coeff_arr2[6];
    calib_data.par_h7 = (int8_t)coeff_arr2[7];
}


/* ==================== CALIBRATION DATA READING ==================== */

esp_err_t bme680_read_calibration_data(void)
{
    // Temporary buffers for the two calibration register blocks
    uint8_t coeff_arr1[BME680_CALIB_ADDR1_LENGTH];
    uint8_t coeff_arr2[BME680_CALIB_ADDR2_LENGTH];

    // Calibration data is not considered valid until both blocks
    // have been read and decoded successfully.
    calibration_data_loaded = false;

    // Read the first calibration block
    esp_err_t result = bme680_read_registers(
        BME680_REG_CALIB_ADDR1,
        coeff_arr1,
        sizeof(coeff_arr1)
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to read first calibration block");
        return result;
    }

    ESP_LOGI(TAG, "First calibration block read successfully");

    // Read the second calibration block
    result = bme680_read_registers(
        BME680_REG_CALIB_ADDR2,
        coeff_arr2,
        sizeof(coeff_arr2)
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to read second calibration block");
        return result;
    }

    ESP_LOGI(TAG, "Second calibration block read successfully");

    // Convert raw calibration bytes into usable coefficients
    bme680_decode_calibration(coeff_arr1, coeff_arr2);

    // Both blocks have been read and decoded
    calibration_data_loaded = true;

    ESP_LOGI(TAG, "Calibration data loaded successfully");

    return ESP_OK;
}

/* ==================== CALIBRATION DATA ACCESS ==================== */

esp_err_t bme680_get_calibration_data(
    bme680_calib_data_t *calib
)
{
    // Validate the output pointer
    if (calib == NULL)
    {
        ESP_LOGE(TAG, "Invalid calibration data pointer");
        return ESP_ERR_INVALID_ARG;
    }

    // Ensure calibration data has been loaded successfully
    if (!calibration_data_loaded)
    {
        ESP_LOGE(TAG, "Calibration data is not available");
        return ESP_ERR_INVALID_STATE;
    }

    // Copy the stored calibration structure to the caller
    *calib = calib_data;

    return ESP_OK;
}

/* ==================== REGISTER WRITING ==================== */

esp_err_t bme680_write_register(
    uint8_t register_address,
    uint8_t value
)
{
    // Ensure the BME680 device has been initialized
    if (bme680_handle == NULL)
    {
        ESP_LOGE(TAG, "BME680 device is not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    // First byte contains register address.
    // Second byte contains the value to write.
    uint8_t write_buffer[2] = {
        register_address,
        value
    };

    // Transmit both bytes to the BME680
    esp_err_t result = i2c_master_transmit(
        bme680_handle,
        write_buffer,
        sizeof(write_buffer),
        I2C_TRANSACTION_TIMEOUT_MS
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to write register 0x%02X: %s",
                 register_address,
                 esp_err_to_name(result));
        return result;
    }

    return ESP_OK;
}

/* ==================== SENSOR CONFIGURATION ==================== */

esp_err_t bme680_configure_sensor(void)
{
    // Configure humidity oversampling to x1
    esp_err_t result = bme680_write_register(
        BME680_REG_CTRL_HUM,
        BME680_CTRL_HUM_OSRS_X1
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Humidity configuration failed");
        return result;
    }

    // Configure temperature x1, pressure x1 and forced mode
    // This write also applies the humidity oversampling setting.
    result = bme680_write_register(
        BME680_REG_CTRL_MEAS,
        BME680_CTRL_MEAS_SETTINGS
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Measurement configuration failed");
        return result;
    }

    ESP_LOGI(TAG, "BME680 measurement configured successfully");

    return ESP_OK;
}

/* ==================== MEASUREMENT COMPLETION ==================== */

esp_err_t bme680_wait_for_measurement(void)
{
    uint8_t status = 0;

    // Record when measurement waiting begins
    int64_t start_time_us = esp_timer_get_time();

    // Convert configured timeout into microseconds
    int64_t timeout_us =
        (int64_t)BME680_MEASUREMENT_TIMEOUT_MS * 1000;

    while (1)
    {
        // Read the measurement status register
        esp_err_t result = bme680_read_registers(
            BME680_REG_MEAS_STATUS,
            &status,
            sizeof(status)
        );

        if (result != ESP_OK)
        {
            ESP_LOGE(TAG, "Failed to read measurement status");
            return result;
        }

        // Check whether the sensor is still measuring
        bool measuring =
            (status & (1U << BME680_STATUS_MEASURING_BIT)) != 0;

        // Check whether new measurement data is available
        bool new_data =
            (status & (1U << BME680_STATUS_NEW_DATA_BIT)) != 0;

        // Measurement is complete when measuring is false
        // and new measurement data is available
        if (!measuring && new_data)
        {
            ESP_LOGI(TAG, "BME680 measurement completed");
            return ESP_OK;
        }

        // Check whether the configured timeout has expired
        int64_t elapsed_us =
            esp_timer_get_time() - start_time_us;

        if (elapsed_us >= timeout_us)
        {
            ESP_LOGE(TAG, "BME680 measurement timed out");
            return ESP_ERR_TIMEOUT;
        }

        // Allow other FreeRTOS tasks to execute before polling again
        vTaskDelay(
            pdMS_TO_TICKS(BME680_STATUS_POLL_INTERVAL_MS)
        );
    }
}

/* ==================== RAW SENSOR DATA READING ==================== */

esp_err_t bme680_read_raw_data(bme680_raw_data_t *raw_data)
{
    // Validate output structure
    if (raw_data == NULL)
    {
        ESP_LOGE(TAG, "Invalid raw data pointer");
        return ESP_ERR_INVALID_ARG;
    }

    // Store eight consecutive measurement bytes
    uint8_t data[BME680_RAW_DATA_LENGTH];

    // Read raw measurement registers
    esp_err_t result = bme680_read_registers(
        BME680_REG_FIELD0,
        data,
        sizeof(data)
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to read raw sensor data");
        return result;
    }

    // Extract pressure ADC value
    raw_data->pressure =
        ((uint32_t)data[0] << 12) |
        ((uint32_t)data[1] << 4)  |
        ((uint32_t)data[2] >> 4);

    // Extract temperature ADC value
    raw_data->temperature =
        ((uint32_t)data[3] << 12) |
        ((uint32_t)data[4] << 4)  |
        ((uint32_t)data[5] >> 4);

    // Extract humidity ADC value
    raw_data->humidity =
        ((uint16_t)data[6] << 8) |
        data[7];

    return ESP_OK;
}
esp_err_t bme680_read_sensor(bme680_sensor_data_t *sensor_data)
{
    if (sensor_data == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    bme680_raw_data_t raw_data;
    bme680_calib_data_t calib;

    int32_t t_fine;

    esp_err_t result;

    // Step 1: Trigger a new forced-mode measurement
    result = bme680_configure_sensor();

    if (result != ESP_OK)
    {
        return result;
    }

    // Step 2: Wait for measurement completion
    result = bme680_wait_for_measurement();

    if (result != ESP_OK)
    {
        return result;
    }

    // Step 3: Read raw ADC values
    result = bme680_read_raw_data(&raw_data);

    if (result != ESP_OK)
    {
        return result;
    }

    // Step 4: Retrieve factory calibration coefficients
    result = bme680_get_calibration_data(&calib);

    if (result != ESP_OK)
    {
        return result;
    }

    // Step 5: Compensate temperature and calculate t_fine
    result = bme680_compensate_temperature(
        raw_data.temperature,
        &calib,
        &sensor_data->temperature_centi_c,
        &t_fine
    );

    if (result != ESP_OK)
    {
        return result;
    }

    // Step 6: Compensate pressure
    result = bme680_compensate_pressure(
        raw_data.pressure,
        &calib,
        t_fine,
        &sensor_data->pressure_pa
    );

    if (result != ESP_OK)
    {
        return result;
    }

    // Step 7: Compensate humidity
    result = bme680_compensate_humidity(
        raw_data.humidity,
        &calib,
        sensor_data->temperature_centi_c,
        &sensor_data->humidity_milli_percent
    );

    if (result != ESP_OK)
    {
        return result;
    }

    return ESP_OK;
}
