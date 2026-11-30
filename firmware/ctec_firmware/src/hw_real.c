/*
 * Real sensors on the CTEC board. Compiled when CTEC_SIMULATION is NOT defined.
 *
 * Drivers: Jiachen's max31865.c / bme280.c / ds18b20.c (verified on the
 * board on 2026-11-26 and 2026-11-30). DS18B20 is used without blocking:
 * a conversion is started on one control period and read on the next.
 */
#ifndef CTEC_SIMULATION

#include "hw.h"
#include "config.h"
#include "pinout.h"
#include "max31865.h"
#include "bme280.h"
#include "ds18b20.h"

#include <math.h>
#include "pico/stdlib.h"

static max31865_t rtd;
static bool rtd_ready;

static bme280_t bme;
static bool bme_ready;
static bme280_error_t bme_init_err;

/* DS18B20 non-blocking state */
#define DS_CONVERT_MS   800u     /* datasheet max 750 ms at 12 bit */
#define DS_STALE_MS     3000u    /* older value than this = invalid */
static bool     ds_pending;
static uint32_t ds_started_ms;
static bool     ds_have_value;
static float    ds_value;
static uint32_t ds_value_ms;
static ds18b20_error_t ds_err;

static uint32_t now_ms(void) {
    return to_ms_since_boot(get_absolute_time());
}

void hw_init(void) {
    rtd_ready = max31865_init(&rtd, MAX31865_SPI,
                              PIN_MAX_MISO, PIN_MAX_CS, PIN_MAX_SCK, PIN_MAX_MOSI,
                              RTD_REF_OHM, RTD_NOMINAL_OHM);

#if HAVE_HUMIDITY_SENSOR
    bme_ready = bme280_init(&bme, BME280_I2C, PIN_BME_SDA, PIN_BME_SCL,
                            100000, &bme_init_err);
#endif

#if HAVE_HEATSINK_SENSOR
    ds18b20_init(PIN_DS18B20);
    ds_pending = ds18b20_start_conversion(PIN_DS18B20, &ds_err);
    ds_started_ms = now_ms();
#endif

#if HAVE_DOOR_SWITCH
    gpio_init(PIN_DOOR_SW);
    gpio_set_dir(PIN_DOOR_SW, GPIO_IN);
    gpio_pull_up(PIN_DOOR_SW);
#endif
}

static void read_chamber(sensors_t *s) {
    uint8_t fault = 0;
    float t = NAN;
    s->chamber_err = "";
    if (!rtd_ready) {
        /* try again: a loose wire at power-up should not need a reboot */
        rtd_ready = max31865_init(&rtd, MAX31865_SPI,
                                  PIN_MAX_MISO, PIN_MAX_CS, PIN_MAX_SCK, PIN_MAX_MOSI,
                                  RTD_REF_OHM, RTD_NOMINAL_OHM);
        s->chamber_err = "INIT";
    } else if (!max31865_read_temperature(&rtd, &t, &fault)) {
        s->chamber_err = fault ? "RTD_FAULT" : "RANGE";
        t = NAN;
    }
    s->chamber_c = t;
    s->chamber_ok = !isnan(t);
}

static void read_bme(sensors_t *s) {
    s->bme_temp_c = NAN;
    s->humidity_pct = NAN;
    s->bme_ok = false;
    s->bme_err = "";
#if HAVE_HUMIDITY_SENSOR
    if (!bme_ready) {
        s->bme_err = bme280_error_string(bme_init_err);
        return;
    }
    bme280_error_t e = BME280_ERROR_NONE;
    float t, rh;
    if (bme280_read_temperature_humidity(&bme, &t, &rh, &e)) {
        s->bme_temp_c = t;
        s->humidity_pct = rh;
        s->bme_ok = true;
    } else {
        s->bme_err = bme280_error_string(e);
    }
#else
    s->bme_err = "DISABLED";
#endif
}

static void read_heatsink(sensors_t *s) {
    s->heatsink_c = NAN;
    s->heatsink_ok = false;
    s->heatsink_err = "";
#if HAVE_HEATSINK_SENSOR
    uint32_t now = now_ms();

    /* 1. result of the conversion started on an earlier period */
    if (ds_pending && (uint32_t)(now - ds_started_ms) >= DS_CONVERT_MS) {
        float t;
        if (ds18b20_read_result(PIN_DS18B20, &t, &ds_err)) {
            ds_value = t;
            ds_value_ms = now;
            ds_have_value = true;
        }
        ds_pending = false;
    }
    /* 2. start the next one; it finishes while we do other work */
    if (!ds_pending) {
        ds_pending = ds18b20_start_conversion(PIN_DS18B20, &ds_err);
        ds_started_ms = now;
    }

    if (ds_have_value && (uint32_t)(now - ds_value_ms) < DS_STALE_MS) {
        s->heatsink_c = ds_value;
        s->heatsink_ok = true;
    } else {
        s->heatsink_err = ds_err == DS18B20_ERROR_CRC ? "CRC"
                        : ds_err == DS18B20_ERROR_NO_PRESENCE ? "NO_PRESENCE" : "NO_DATA";
    }
#else
    s->heatsink_err = "DISABLED";
#endif
}

void hw_read(sensors_t *s) {
    read_chamber(s);
    read_bme(s);
    read_heatsink(s);
#if HAVE_DOOR_SWITCH
    s->door_raw = gpio_get(PIN_DOOR_SW) ? 1 : 0;
    s->door_open = s->door_raw == 1;
#else
    s->door_raw = -1;
    s->door_open = false;
#endif
}

void hw_sim_advance(float applied_pct, float dt_s) {
    (void)applied_pct;
    (void)dt_s;
}

const char *hw_mode_name(void) {
    return "HW";
}

bool hw_sim_command(const char *name, const char *arg, char *reply, int len) {
    (void)name; (void)arg; (void)reply; (void)len;
    return false;
}

#endif /* !CTEC_SIMULATION */
