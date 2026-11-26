#ifndef MAX31865_H
#define MAX31865_H

#include <stdbool.h>
#include <stdint.h>

#include "hardware/spi.h"

typedef struct {
    spi_inst_t *spi;
    uint cs_pin;
    float rref_ohms;
    float rtd_nominal_ohms;
} max31865_t;

// Initialize a MAX31865 using SPI mode 1. The MAX31865 supports modes 1 and 3.
// For this project, use GP16=MISO, GP17=CS, GP18=SCK, GP19=MOSI,
// RREF=4300 ohms, and a 1000-ohm PT1000 RTD.
bool max31865_init(max31865_t *device,
                   spi_inst_t *spi,
                   uint miso_pin,
                   uint cs_pin,
                   uint sck_pin,
                   uint mosi_pin,
                   float rref_ohms,
                   float rtd_nominal_ohms);

bool max31865_read_resistance(max31865_t *device,
                              float *resistance_ohms,
                              uint8_t *fault_status);

bool max31865_read_temperature(max31865_t *device,
                               float *temperature_c,
                               uint8_t *fault_status);

#endif
