/* Simulated sensors. Compiled only when CTEC_SIMULATION is defined. */
#ifdef CTEC_SIMULATION

#include "hw.h"
#include "sim_plant.h"
#include "config.h"
#include "pinout.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "pico/stdlib.h"

static sim_plant_t plant;

void hw_init(void) {
    sim_plant_default(&plant);
#if HAVE_DOOR_SWITCH
    gpio_init(PIN_DOOR_SW);
    gpio_set_dir(PIN_DOOR_SW, GPIO_IN);
    gpio_pull_up(PIN_DOOR_SW);
#endif
}

void hw_read(sensors_t *s) {
    s->chamber_c = sim_plant_read_chamber(&plant);
    s->chamber_ok = !isnan(s->chamber_c);
    s->chamber_err = s->chamber_ok ? "" : "SIM_FAULT";
    /* BME280 sits on the wall: a bit behind the air temperature */
    s->bme_temp_c = s->chamber_ok ? s->chamber_c - 0.5f : NAN;
    s->humidity_pct = 40.0f;
    s->bme_ok = s->chamber_ok;
    s->bme_err = "";
    s->heatsink_c = sim_plant_read_heatsink(&plant);
    s->heatsink_ok = true;
    s->heatsink_err = "";
#if HAVE_DOOR_SWITCH
    /* A real button on GP2 works in simulation too: pressed = magnet = closed. */
    s->door_raw = gpio_get(PIN_DOOR_SW) ? 1 : 0;
    s->door_open = s->door_raw == 1;
#else
    s->door_raw = -1;
    s->door_open = false;
#endif
}

void hw_sim_advance(float applied_pct, float dt_s) {
    sim_plant_step(&plant, applied_pct, dt_s);
}

const char *hw_mode_name(void) {
    return "SIM";
}

/*
 *   SIM_FAULT SENSOR | HEATSINK | NONE
 *   SIM_AMBIENT <degC>       set ambient temperature
 *   SIM_MODEL <k_heat> <k_cool> <tau_s> <theta_s>
 *   SIM_RESET                chamber back to ambient
 */
bool hw_sim_command(const char *name, const char *arg, char *reply, int len) {
    if (strcasecmp(name, "SIM_FAULT") == 0) {
        if (strcasecmp(arg, "SENSOR") == 0)        plant.fault_sensor = true;
        else if (strcasecmp(arg, "HEATSINK") == 0) plant.fault_heatsink = true;
        else if (strcasecmp(arg, "NONE") == 0) {
            plant.fault_sensor = false;
            plant.fault_heatsink = false;
        } else {
            snprintf(reply, len, "ERR BAD_ARG SENSOR|HEATSINK|NONE");
            return true;
        }
        snprintf(reply, len, "OK SIM_FAULT %s", arg);
        return true;
    }
    if (strcasecmp(name, "SIM_AMBIENT") == 0) {
        char *end;
        float t = strtof(arg, &end);
        if (end == arg) { snprintf(reply, len, "ERR BAD_ARG"); return true; }
        plant.t_amb_c = t;
        snprintf(reply, len, "OK SIM_AMBIENT %.2f", t);
        return true;
    }
    if (strcasecmp(name, "SIM_MODEL") == 0) {
        float kh, kc, tau, th;
        if (sscanf(arg, "%f %f %f %f", &kh, &kc, &tau, &th) != 4 ||
            tau <= 0.0f || th < 0.0f) {
            snprintf(reply, len, "ERR BAD_ARG k_heat k_cool tau_s theta_s");
            return true;
        }
        plant.k_heat = kh; plant.k_cool = kc;
        plant.tau_s = tau; plant.theta_s = th;
        snprintf(reply, len, "OK SIM_MODEL %.3f %.3f %.1f %.1f", kh, kc, tau, th);
        return true;
    }
    if (strcasecmp(name, "SIM_RESET") == 0) {
        /* temperatures back to ambient; model parameters are kept */
        plant.t_c = plant.t_amb_c;
        plant.hs_c = plant.t_amb_c;
        memset(plant.ubuf, 0, sizeof(plant.ubuf));
        plant.fault_sensor = false;
        plant.fault_heatsink = false;
        snprintf(reply, len, "OK SIM_RESET");
        return true;
    }
    return false;
}

#endif /* CTEC_SIMULATION */
