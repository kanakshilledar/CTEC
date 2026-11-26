#include "bme280.h"

#include <stddef.h>

#include "pico/stdlib.h"

#define BME280_REG_CALIB_TP       0x88
#define BME280_REG_CALIB_H1       0xA1
#define BME280_REG_CALIB_H2       0xE1
#define BME280_REG_ID             0xD0
#define BME280_REG_RESET          0xE0
#define BME280_REG_CTRL_HUM       0xF2
#define BME280_REG_STATUS         0xF3
#define BME280_REG_CTRL_MEAS      0xF4
#define BME280_REG_CONFIG         0xF5
#define BME280_REG_DATA           0xF7
#define BME280_CHIP_ID            0x60

static uint16_t read_u16_le(const uint8_t *bytes) {
    return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static int16_t read_s16_le(const uint8_t *bytes) {
    return (int16_t)read_u16_le(bytes);
}

static int16_t sign_extend_12(uint16_t value) {
    value &= 0x0FFF;
    if (value & 0x0800) {
        value |= 0xF000;
    }
    return (int16_t)value;
}

static bool read_registers(bme280_t *device,
                            uint8_t start_register,
                            uint8_t *data,
                            size_t length) {
    int written = i2c_write_blocking(device->i2c,
                                     device->address,
                                     &start_register,
                                     1,
                                     true);
    if (written != 1) {
        return false;
    }
    return i2c_read_blocking(device->i2c,
                             device->address,
                             data,
                             length,
                             false) == (int)length;
}

static bool write_register(bme280_t *device,
                           uint8_t reg,
                           uint8_t value) {
    uint8_t payload[2] = {reg, value};
    return i2c_write_blocking(device->i2c,
                              device->address,
                              payload,
                              sizeof(payload),
                              false) == (int)sizeof(payload);
}

static bool detect_device(bme280_t *device,
                          bme280_error_t *error) {
    static const uint8_t addresses[] = {0x76, 0x77};
    uint8_t chip_id = 0;
    bool address_responded = false;

    for (unsigned i = 0; i < sizeof(addresses); ++i) {
        device->address = addresses[i];
        chip_id = 0;
        if (read_registers(device, BME280_REG_ID, &chip_id, 1)) {
            address_responded = true;
            device->probe_address = addresses[i];
            device->observed_chip_id = chip_id;
            if (chip_id == BME280_CHIP_ID) {
                return true;
            }
        }
    }

    if (error != NULL) {
        *error = address_responded ? BME280_ERROR_BAD_CHIP_ID
                                   : BME280_ERROR_NOT_FOUND;
    }
    return false;
}

static bool load_calibration(bme280_t *device) {
    uint8_t temp_pressure[26];
    uint8_t humidity[7];
    uint8_t h1 = 0;

    if (!read_registers(device, BME280_REG_CALIB_TP, temp_pressure,
                        sizeof(temp_pressure)) ||
        !read_registers(device, BME280_REG_CALIB_H1, &h1, 1) ||
        !read_registers(device, BME280_REG_CALIB_H2, humidity,
                        sizeof(humidity))) {
        return false;
    }

    device->dig_t1 = read_u16_le(&temp_pressure[0]);
    device->dig_t2 = read_s16_le(&temp_pressure[2]);
    device->dig_t3 = read_s16_le(&temp_pressure[4]);
    device->dig_h1 = h1;
    device->dig_h2 = read_s16_le(&humidity[0]);
    device->dig_h3 = humidity[2];
    device->dig_h4 = sign_extend_12(((uint16_t)humidity[3] << 4) |
                                    (humidity[4] & 0x0F));
    device->dig_h5 = sign_extend_12(((uint16_t)humidity[5] << 4) |
                                    (humidity[4] >> 4));
    device->dig_h6 = (int8_t)humidity[6];

    return device->dig_t1 != 0 && device->dig_t1 != 0xFFFF;
}

bool bme280_init(bme280_t *device,
                 i2c_inst_t *i2c,
                 uint sda_pin,
                 uint scl_pin,
                 uint32_t baudrate,
                 bme280_error_t *error) {
    if (error != NULL) {
        *error = BME280_ERROR_NONE;
    }
    if (device == NULL || i2c == NULL) {
        if (error != NULL) {
            *error = BME280_ERROR_COMMUNICATION;
        }
        return false;
    }

    device->i2c = i2c;
    device->probe_address = 0;
    device->observed_chip_id = 0;
    i2c_init(i2c, baudrate);
    gpio_set_function(sda_pin, GPIO_FUNC_I2C);
    gpio_set_function(scl_pin, GPIO_FUNC_I2C);
    gpio_pull_up(sda_pin);
    gpio_pull_up(scl_pin);
    sleep_ms(3);

    if (!detect_device(device, error)) {
        return false;
    }

    if (!write_register(device, BME280_REG_RESET, 0xB6)) {
        if (error != NULL) {
            *error = BME280_ERROR_COMMUNICATION;
        }
        return false;
    }
    sleep_ms(5);

    // Wait for calibration NVM copy to finish after soft reset.
    bool nvm_ready = false;
    for (unsigned i = 0; i < 10; ++i) {
        uint8_t status = 0;
        if (!read_registers(device, BME280_REG_STATUS, &status, 1)) {
            if (error != NULL) {
                *error = BME280_ERROR_COMMUNICATION;
            }
            return false;
        }
        if ((status & 0x01) == 0) {
            nvm_ready = true;
            break;
        }
        sleep_ms(1);
    }
    if (!nvm_ready) {
        if (error != NULL) {
            *error = BME280_ERROR_TIMEOUT;
        }
        return false;
    }

    if (!load_calibration(device)) {
        if (error != NULL) {
            *error = BME280_ERROR_CALIBRATION;
        }
        return false;
    }

    // Humidity x1; temperature x2. Pressure is disabled because this project
    // needs chamber temperature and humidity only. Forced mode is started per read.
    if (!write_register(device, BME280_REG_CONFIG, 0x00) ||
        !write_register(device, BME280_REG_CTRL_HUM, 0x01) ||
        !write_register(device, BME280_REG_CTRL_MEAS, 0x40)) {
        if (error != NULL) {
            *error = BME280_ERROR_COMMUNICATION;
        }
        return false;
    }

    return true;
}

static float compensate_temperature(bme280_t *device, uint32_t adc_t) {
    float var1 = (((float)adc_t / 16384.0f) -
                  ((float)device->dig_t1 / 1024.0f)) * (float)device->dig_t2;
    float delta = ((float)adc_t / 131072.0f) -
                  ((float)device->dig_t1 / 8192.0f);
    float var2 = delta * delta * (float)device->dig_t3;
    float t_fine = var1 + var2;
    device->t_fine = (int32_t)t_fine;
    return t_fine / 5120.0f;
}

static float compensate_humidity(const bme280_t *device, uint16_t adc_h) {
    float fine = (float)device->t_fine - 76800.0f;
    float humidity = ((float)adc_h -
                      ((float)device->dig_h4 * 64.0f +
                       (float)device->dig_h5 / 16384.0f * fine)) *
                     ((float)device->dig_h2 / 65536.0f *
                      (1.0f + (float)device->dig_h6 / 67108864.0f * fine *
                       (1.0f + (float)device->dig_h3 / 67108864.0f * fine)));
    humidity *= 1.0f - (float)device->dig_h1 * humidity / 524288.0f;

    if (humidity < 0.0f) {
        humidity = 0.0f;
    } else if (humidity > 100.0f) {
        humidity = 100.0f;
    }
    return humidity;
}

bool bme280_read_temperature_humidity(bme280_t *device,
                                      float *temperature_c,
                                      float *relative_humidity_percent,
                                      bme280_error_t *error) {
    if (error != NULL) {
        *error = BME280_ERROR_NONE;
    }
    if (device == NULL || temperature_c == NULL ||
        relative_humidity_percent == NULL) {
        if (error != NULL) {
            *error = BME280_ERROR_COMMUNICATION;
        }
        return false;
    }

    // Trigger a forced-mode conversion. Humidity settings take effect when
    // ctrl_meas is written, as specified by Bosch.
    if (!write_register(device, BME280_REG_CTRL_MEAS, 0x41)) {
        if (error != NULL) {
            *error = BME280_ERROR_COMMUNICATION;
        }
        return false;
    }

    bool measurement_ready = false;
    for (unsigned i = 0; i < 30; ++i) {
        uint8_t status = 0;
        if (!read_registers(device, BME280_REG_STATUS, &status, 1)) {
            if (error != NULL) {
                *error = BME280_ERROR_COMMUNICATION;
            }
            return false;
        }
        if ((status & 0x08) == 0) {
            measurement_ready = true;
            break;
        }
        sleep_ms(1);
    }
    if (!measurement_ready) {
        if (error != NULL) {
            *error = BME280_ERROR_TIMEOUT;
        }
        return false;
    }

    // Burst read keeps temperature and humidity from the same conversion.
    uint8_t data[8];
    if (!read_registers(device, BME280_REG_DATA, data, sizeof(data))) {
        if (error != NULL) {
            *error = BME280_ERROR_COMMUNICATION;
        }
        return false;
    }

    uint32_t adc_t = ((uint32_t)data[3] << 12) |
                     ((uint32_t)data[4] << 4) |
                     ((uint32_t)data[5] >> 4);
    uint16_t adc_h = ((uint16_t)data[6] << 8) | data[7];
    *temperature_c = compensate_temperature(device, adc_t);
    *relative_humidity_percent = compensate_humidity(device, adc_h);
    return true;
}

const char *bme280_error_string(bme280_error_t error) {
    switch (error) {
        case BME280_ERROR_NONE: return "NONE";
        case BME280_ERROR_NOT_FOUND: return "NOT_FOUND";
        case BME280_ERROR_BAD_CHIP_ID: return "BAD_CHIP_ID";
        case BME280_ERROR_COMMUNICATION: return "I2C";
        case BME280_ERROR_CALIBRATION: return "CALIBRATION";
        case BME280_ERROR_TIMEOUT: return "TIMEOUT";
        default: return "UNKNOWN";
    }
}
