/*
 * CTEC pin assignment (Pico 2 / RP2350)
 *
 * Source: CTEC schematic, confirmed by Yunxiang and Kanak on 2026-11-16
 * ("the pin assignment is exactly the same as in the schematic").
 *
 * Every other file uses these names only. If the wiring changes,
 * change it here and nowhere else.
 */
#ifndef CTEC_PINOUT_H
#define CTEC_PINOUT_H

/* ---- H-bridge, BTS7960 (IBT-2). R_EN / L_EN are tied to the enable rail. ---- */
#define PIN_TEC_RPWM      14    /* connector "P", PWM slice 7 channel A */
#define PIN_TEC_LPWM      15    /* connector "D", PWM slice 7 channel B */

/* ---- Fan ---- */
#define PIN_FAN_PWM       12    /* connector "F", PWM slice 6 channel A */

/* ---- MAX31865 RTD converter on SPI0 ---- */
#define MAX31865_SPI      spi0
#define PIN_MAX_SCK       18    /* SPI0 SCK */
#define PIN_MAX_MOSI      19    /* SPI0 TX  -> SDI */
#define PIN_MAX_MISO      16    /* SPI0 RX  <- SDO */
#define PIN_MAX_CS        17    /* plain GPIO, active low */
#define PIN_MAX_DRDY      20    /* data ready, active low (not used yet) */

/* ---- DS18B20 heatsink sensor, 1-Wire (driver not written yet) ---- */
#define PIN_DS18B20       6

/* ---- BME280 humidity sensor on I2C0 (driver not written yet) ---- */
#define BME280_I2C        i2c0
#define PIN_BME_SDA       4
#define PIN_BME_SCL       5

/* ---- Door reed switch (closed door = pulled to GND, assumed) ---- */
#define PIN_DOOR_SW       2

/* ---- UART0, purpose not confirmed; not initialised ---- */
#define PIN_UART_TX       0
#define PIN_UART_RX       1

#endif
