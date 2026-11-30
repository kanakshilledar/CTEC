#include "ds18b20.h"

#include "pico/stdlib.h"
#include "hardware/sync.h"

#define DS18B20_CMD_SKIP_ROM       0xCC
#define DS18B20_CMD_CONVERT_T      0x44
#define DS18B20_CMD_READ_SCRATCHPAD 0xBE

static void bus_drive_low(uint pin) {
    gpio_put(pin, 0);
    gpio_set_dir(pin, GPIO_OUT);
}

static void bus_release(uint pin) {
    gpio_set_dir(pin, GPIO_IN);
}

/* [ctec_firmware] Each 1-Wire slot is timed in microseconds. An interrupt
 * (USB, timer) in the middle of a slot breaks the timing and gives CRC or
 * presence errors, so interrupts are off for the length of one slot. */
static bool bus_reset(uint pin) {
    uint32_t irq = save_and_disable_interrupts();
    bus_drive_low(pin);
    busy_wait_us_32(480);
    bus_release(pin);
    busy_wait_us_32(70);
    bool presence = gpio_get(pin) == 0;
    restore_interrupts(irq);
    busy_wait_us_32(410);
    return presence;
}

static void bus_write_bit(uint pin, bool bit) {
    uint32_t irq = save_and_disable_interrupts();
    bus_drive_low(pin);
    if (bit) {
        busy_wait_us_32(6);  // Release within the DS18B20's 15 us write-1 limit.
        bus_release(pin);
        busy_wait_us_32(64);
    } else {
        busy_wait_us_32(60);
        bus_release(pin);
        busy_wait_us_32(10);
    }
    restore_interrupts(irq);
}

static bool bus_read_bit(uint pin) {
    uint32_t irq = save_and_disable_interrupts();
    bus_drive_low(pin);
    busy_wait_us_32(3);
    bus_release(pin);
    busy_wait_us_32(10);
    bool bit = gpio_get(pin) != 0;
    restore_interrupts(irq);
    busy_wait_us_32(55);
    return bit;
}

static void bus_write_byte(uint pin, uint8_t value) {
    for (unsigned bit = 0; bit < 8; ++bit) {
        bus_write_bit(pin, (value & (1u << bit)) != 0);
    }
}

static uint8_t bus_read_byte(uint pin) {
    uint8_t value = 0;
    for (unsigned bit = 0; bit < 8; ++bit) {
        if (bus_read_bit(pin)) {
            value |= (uint8_t)(1u << bit);
        }
    }
    return value;
}

static uint8_t dallas_crc8(const uint8_t *data, unsigned length) {
    uint8_t crc = 0;
    for (unsigned i = 0; i < length; ++i) {
        uint8_t in_byte = data[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            uint8_t mix = (crc ^ in_byte) & 0x01;
            crc >>= 1;
            if (mix) {
                crc ^= 0x8C;
            }
            in_byte >>= 1;
        }
    }
    return crc;
}

bool ds18b20_init(uint data_pin) {
    gpio_init(data_pin);
    gpio_put(data_pin, 0);
    gpio_disable_pulls(data_pin);
    bus_release(data_pin);
    return true;
}

bool ds18b20_read_temperature(uint data_pin,
                              float *temperature_c,
                              ds18b20_error_t *error) {
    if (temperature_c == NULL) {
        if (error != NULL) {
            *error = DS18B20_ERROR_NO_PRESENCE;
        }
        return false;
    }

    if (!bus_reset(data_pin)) {
        if (error != NULL) {
            *error = DS18B20_ERROR_NO_PRESENCE;
        }
        return false;
    }

    // Externally powered sensor; wait the 12-bit maximum conversion time.
    bus_write_byte(data_pin, DS18B20_CMD_SKIP_ROM);
    bus_write_byte(data_pin, DS18B20_CMD_CONVERT_T);
    sleep_ms(750);

    if (!bus_reset(data_pin)) {
        if (error != NULL) {
            *error = DS18B20_ERROR_NO_PRESENCE;
        }
        return false;
    }

    bus_write_byte(data_pin, DS18B20_CMD_SKIP_ROM);
    bus_write_byte(data_pin, DS18B20_CMD_READ_SCRATCHPAD);

    uint8_t scratchpad[9];
    for (unsigned i = 0; i < sizeof(scratchpad); ++i) {
        scratchpad[i] = bus_read_byte(data_pin);
    }

    if (dallas_crc8(scratchpad, 8) != scratchpad[8]) {
        if (error != NULL) {
            *error = DS18B20_ERROR_CRC;
        }
        return false;
    }

    int16_t raw = (int16_t)(((uint16_t)scratchpad[1] << 8) | scratchpad[0]);
    *temperature_c = (float)raw / 16.0f;
    if (error != NULL) {
        *error = DS18B20_ERROR_NONE;
    }
    return true;
}

/* ------------------------------------------------------------------------
 * [ctec_firmware] Non-blocking use: the 750 ms conversion runs in the
 * sensor while the main loop keeps going.
 *   ds18b20_start_conversion()  -> returns at once (~2 ms of bus traffic)
 *   ... at least 750 ms later ...
 *   ds18b20_read_result()       -> reads the scratchpad (~6 ms)
 * ------------------------------------------------------------------------ */
bool ds18b20_start_conversion(uint data_pin, ds18b20_error_t *error) {
    if (!bus_reset(data_pin)) {
        if (error != NULL) *error = DS18B20_ERROR_NO_PRESENCE;
        return false;
    }
    bus_write_byte(data_pin, DS18B20_CMD_SKIP_ROM);
    bus_write_byte(data_pin, DS18B20_CMD_CONVERT_T);
    if (error != NULL) *error = DS18B20_ERROR_NONE;
    return true;
}

bool ds18b20_read_result(uint data_pin, float *temperature_c, ds18b20_error_t *error) {
    if (temperature_c == NULL || !bus_reset(data_pin)) {
        if (error != NULL) *error = DS18B20_ERROR_NO_PRESENCE;
        return false;
    }
    bus_write_byte(data_pin, DS18B20_CMD_SKIP_ROM);
    bus_write_byte(data_pin, DS18B20_CMD_READ_SCRATCHPAD);

    uint8_t scratchpad[9];
    for (unsigned i = 0; i < sizeof(scratchpad); ++i) {
        scratchpad[i] = bus_read_byte(data_pin);
    }
    if (dallas_crc8(scratchpad, 8) != scratchpad[8]) {
        if (error != NULL) *error = DS18B20_ERROR_CRC;
        return false;
    }
    int16_t raw = (int16_t)(((uint16_t)scratchpad[1] << 8) | scratchpad[0]);
    *temperature_c = (float)raw / 16.0f;
    if (error != NULL) *error = DS18B20_ERROR_NONE;
    return true;
}
