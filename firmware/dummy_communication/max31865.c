#include "max31865.h"

#include <math.h>
#include <stddef.h>

#include "hardware/gpio.h"
#include "pico/stdlib.h"

#define MAX31865_REG_CONFIG       0x00
#define MAX31865_REG_RTD_MSB      0x01
#define MAX31865_REG_FAULT_STATUS 0x07

#define MAX31865_CONFIG_BIAS       0x80
#define MAX31865_CONFIG_AUTO       0x40
#define MAX31865_CONFIG_50HZ       0x01
#define MAX31865_CONFIG_CLEAR_FAULT 0x02

#define MAX31865_SPI_BAUDRATE 1000000u
#define MAX31865_ADC_SCALE    32768.0f

static void select_device(max31865_t *device) {
    gpio_put(device->cs_pin, 0);
}

static void deselect_device(max31865_t *device) {
    gpio_put(device->cs_pin, 1);
}

static void write_register(max31865_t *device, uint8_t reg, uint8_t value) {
    uint8_t tx[2] = {(uint8_t)(reg | 0x80u), value};
    select_device(device);
    spi_write_blocking(device->spi, tx, sizeof(tx));
    deselect_device(device);
}

static void read_registers(max31865_t *device,
                           uint8_t first_reg,
                           uint8_t *data,
                           size_t length) {
    select_device(device);
    spi_write_blocking(device->spi, &first_reg, 1);
    spi_read_blocking(device->spi, 0xFF, data, length);
    deselect_device(device);
}

static uint8_t read_register(max31865_t *device, uint8_t reg) {
    uint8_t value = 0;
    read_registers(device, reg, &value, 1);
    return value;
}

static void clear_faults(max31865_t *device) {
    const uint8_t config = read_register(device, MAX31865_REG_CONFIG);
    write_register(device, MAX31865_REG_CONFIG,
                   config | MAX31865_CONFIG_CLEAR_FAULT);
}

bool max31865_init(max31865_t *device,
                   spi_inst_t *spi,
                   uint miso_pin,
                   uint cs_pin,
                   uint sck_pin,
                   uint mosi_pin,
                   float rref_ohms,
                   float rtd_nominal_ohms) {
    if (device == NULL || spi == NULL || rref_ohms <= 0.0f ||
        rtd_nominal_ohms <= 0.0f) {
        return false;
    }

    device->spi = spi;
    device->cs_pin = cs_pin;
    device->rref_ohms = rref_ohms;
    device->rtd_nominal_ohms = rtd_nominal_ohms;

    spi_init(spi, MAX31865_SPI_BAUDRATE);
    spi_set_format(spi, 8, SPI_CPOL_0, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_set_function(miso_pin, GPIO_FUNC_SPI);
    gpio_set_function(sck_pin, GPIO_FUNC_SPI);
    gpio_set_function(mosi_pin, GPIO_FUNC_SPI);

    gpio_init(cs_pin);
    gpio_set_dir(cs_pin, GPIO_OUT);
    deselect_device(device);

    // VBIAS on, continuous conversion, 2/4-wire mode, 50 Hz filter.
    // D4=0 selects 2-wire or 4-wire; the breakout jumpers select 2-wire.
    const uint8_t config = MAX31865_CONFIG_BIAS |
                          MAX31865_CONFIG_AUTO |
                          MAX31865_CONFIG_50HZ;
    write_register(device, MAX31865_REG_CONFIG,
                   config | MAX31865_CONFIG_CLEAR_FAULT);
    sleep_ms(100);

    // D7, D6, D4, and D0 should read back as 1, 1, 0, and 1.
    const uint8_t config_readback = read_register(device, MAX31865_REG_CONFIG);
    return (config_readback & 0xD1u) == config;
}

bool max31865_read_resistance(max31865_t *device,
                              float *resistance_ohms,
                              uint8_t *fault_status) {
    if (device == NULL || resistance_ohms == NULL) {
        return false;
    }

    uint8_t rtd_data[2] = {0, 0};
    read_registers(device, MAX31865_REG_RTD_MSB, rtd_data, sizeof(rtd_data));

    const uint8_t fault = read_register(device, MAX31865_REG_FAULT_STATUS);
    if (fault_status != NULL) {
        *fault_status = fault;
    }

    // The RTD LSB register's bit 0 is also the conversion fault flag.
    if ((rtd_data[1] & 0x01u) != 0 || fault != 0) {
        clear_faults(device);
        return false;
    }

    const uint16_t raw_code =
        (uint16_t)((((uint16_t)rtd_data[0] << 8) | rtd_data[1]) >> 1);
    *resistance_ohms = ((float)raw_code * device->rref_ohms) /
                       MAX31865_ADC_SCALE;
    return true;
}

static double rtd_resistance_at_temperature(double temperature_c,
                                            double nominal_ohms) {
    // IEC 60751 Callendar–Van Dusen coefficients for a platinum RTD.
    const double a = 3.9083e-3;
    const double b = -5.775e-7;
    const double c = -4.183e-12;

    double ratio = 1.0 + a * temperature_c + b * temperature_c * temperature_c;
    if (temperature_c < 0.0) {
        ratio += c * (temperature_c - 100.0) * temperature_c *
                 temperature_c * temperature_c;
    }
    return nominal_ohms * ratio;
}

static bool resistance_to_temperature(float resistance_ohms,
                                      float nominal_ohms,
                                      float *temperature_c) {
    if (temperature_c == NULL || resistance_ohms <= 0.0f || nominal_ohms <= 0.0f) {
        return false;
    }

    double low = -200.0;
    double high = 850.0;
    if ((double)resistance_ohms < rtd_resistance_at_temperature(low, nominal_ohms) ||
        (double)resistance_ohms > rtd_resistance_at_temperature(high, nominal_ohms)) {
        return false;
    }

    // Binary search avoids a fragile closed-form inverse of the CVD equation.
    for (unsigned i = 0; i < 40; ++i) {
        const double midpoint = (low + high) * 0.5;
        if (rtd_resistance_at_temperature(midpoint, nominal_ohms) < resistance_ohms) {
            low = midpoint;
        } else {
            high = midpoint;
        }
    }

    *temperature_c = (float)((low + high) * 0.5);
    return isfinite(*temperature_c);
}

bool max31865_read_temperature(max31865_t *device,
                               float *temperature_c,
                               uint8_t *fault_status) {
    if (device == NULL || temperature_c == NULL) {
        return false;
    }

    float resistance_ohms = 0.0f;
    if (!max31865_read_resistance(device, &resistance_ohms, fault_status)) {
        return false;
    }

    return resistance_to_temperature(resistance_ohms,
                                     device->rtd_nominal_ohms,
                                     temperature_c);
}
