/*
 * Simulated chamber, pure C (runs on the Pico in SIMULATION builds and
 * on a PC in tests/host_test.c).
 *
 * Model: first order plus dead time (FOPDT), different gain for heating
 * and cooling, because a Peltier heats much better than it cools.
 *
 *   dT/dt = ( K(u(t - theta)) - (T - T_amb) ) / tau
 *   K(u)  = k_heat * u   (u > 0)
 *         = k_cool * u   (u < 0)
 *
 * After the open-loop step tests, replace the numbers in
 * sim_plant_default() with the measured K, tau and theta.
 */
#ifndef CTEC_SIM_PLANT_H
#define CTEC_SIM_PLANT_H

#include <stdbool.h>

#define SIM_DELAY_BUF  512   /* max dead time in steps */

typedef struct {
    /* parameters */
    float t_amb_c;     /* ambient temperature */
    float k_heat;      /* degC per % output, heating */
    float k_cool;      /* degC per % output, cooling */
    float tau_s;       /* chamber time constant */
    float theta_s;     /* dead time */
    float k_hs;        /* heatsink rise in degC per % of |output| */
    float tau_hs_s;    /* heatsink time constant */
    float noise_c;     /* +- sensor noise amplitude */

    /* fault injection for testing the safety logic */
    bool  fault_sensor;    /* chamber sensor reads NaN */
    bool  fault_heatsink;  /* heatsink reads +40 degC too hot */

    /* state */
    float t_c;         /* chamber temperature */
    float hs_c;        /* heatsink temperature */
    float ubuf[SIM_DELAY_BUF];
    int   head;
    unsigned rng;
} sim_plant_t;

void  sim_plant_default(sim_plant_t *s);
void  sim_plant_step(sim_plant_t *s, float u_pct, float dt_s);
float sim_plant_read_chamber(sim_plant_t *s);   /* with noise / faults */
float sim_plant_read_heatsink(sim_plant_t *s);

#endif
