#ifndef DS18B20_H
#define DS18B20_H

#include <stdbool.h>
#include <stdint.h>

#include "hardware/gpio.h"

typedef enum {
    DS18B20_ERROR_NONE = 0,
    DS18B20_ERROR_NO_PRESENCE,
    DS18B20_ERROR_CRC
} ds18b20_error_t;

// The bus requires an external 4.7 kOhm pull-up from DQ to 3.3 V.
bool ds18b20_init(uint data_pin);
bool ds18b20_read_temperature(uint data_pin,
                              float *temperature_c,
                              ds18b20_error_t *error);

#endif
