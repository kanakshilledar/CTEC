#ifndef BME280_H
#define BME280_H

#include <stdbool.h>
#include <stdint.h>

#include "hardware/i2c.h"

typedef enum {
    BME280_ERROR_NONE = 0,
    BME280_ERROR_NOT_FOUND,
    BME280_ERROR_BAD_CHIP_ID,
    BME280_ERROR_COMMUNICATION,
    BME280_ERROR_CALIBRATION,
    BME280_ERROR_TIMEOUT
} bme280_error_t;

typedef struct {
    i2c_inst_t *i2c;
    uint8_t address;
    uint8_t probe_address;
    uint8_t observed_chip_id;
    uint16_t dig_t1;
    int16_t dig_t2;
    int16_t dig_t3;
    uint8_t dig_h1;
    int16_t dig_h2;
    uint8_t dig_h3;
    int16_t dig_h4;
    int16_t dig_h5;
    int8_t dig_h6;
    int32_t t_fine;
} bme280_t;

// CTEC J10 uses I2C: GP4/SDA (Pico physical pin 6), GP5/SCL (pin 7).
// The driver probes both legal BME280 I2C addresses, 0x76 and 0x77.
bool bme280_init(bme280_t *device,
                 i2c_inst_t *i2c,
                 uint sda_pin,
                 uint scl_pin,
                 uint32_t baudrate,
                 bme280_error_t *error);

bool bme280_read_temperature_humidity(bme280_t *device,
                                      float *temperature_c,
                                      float *relative_humidity_percent,
                                      bme280_error_t *error);

const char *bme280_error_string(bme280_error_t error);

#endif
