/*
 * Sensor interface. Control code only talks to this.
 *
 * Two implementations, selected at build time:
 *   hw_sim.c   (CTEC_SIMULATION)  simulated chamber, for testing at home
 *   hw_real.c                     real sensors on the CTEC board
 *                                 (drivers by Jiachen: max31865.c, bme280.c, ds18b20.c)
 */
#ifndef CTEC_HW_H
#define CTEC_HW_H

#include <stdbool.h>

typedef struct {
    float chamber_c;       /* PT1000 via MAX31865: the PID input */
    bool  chamber_ok;
    float bme_temp_c;      /* BME280 temperature (cross-check only) */
    float humidity_pct;    /* BME280 relative humidity */
    bool  bme_ok;
    float heatsink_c;      /* DS18B20 */
    bool  heatsink_ok;
    int   door_raw;        /* GP2 level: 1 = no magnet (open), 0 = magnet (closed); -1 = not read */
    bool  door_open;

    /* short reason when a reading is invalid, for GET_STATUS */
    const char *chamber_err;
    const char *bme_err;
    const char *heatsink_err;
} sensors_t;

void hw_init(void);

/* Read all sensors. Called once per control period. Never blocks for long. */
void hw_read(sensors_t *s);

/* Tell the model what output was applied, and how much (simulated)
 * time passed. Does nothing on real hardware. */
void hw_sim_advance(float applied_pct, float dt_s);

/* "SIM" or "HW", for GET_INFO */
const char *hw_mode_name(void);

/* Simulation-only commands (fault injection, model parameters).
 * Returns false if the command is not known / not available. */
bool hw_sim_command(const char *name, const char *arg, char *reply, int reply_len);

#endif
