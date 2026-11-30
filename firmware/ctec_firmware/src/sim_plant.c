#include "sim_plant.h"
#include <math.h>
#include <string.h>

void sim_plant_default(sim_plant_t *s) {
    memset(s, 0, sizeof(*s));
    /* Guessed values. Replace after the step tests. */
    s->t_amb_c  = 22.0f;
    s->k_heat   = 0.60f;   /* +100 % -> +60 degC above ambient */
    s->k_cool   = 0.35f;   /* -100 % -> -35 degC below ambient */
    s->tau_s    = 600.0f;  /* 10 min */
    s->theta_s  = 30.0f;   /* 30 s */
    s->k_hs     = 0.25f;
    s->tau_hs_s = 120.0f;
    s->noise_c  = 0.02f;

    s->t_c  = s->t_amb_c;
    s->hs_c = s->t_amb_c;
    s->rng  = 12345u;
}

void sim_plant_step(sim_plant_t *s, float u, float dt_s) {
    if (dt_s <= 0.0f) return;

    /* dead time: store u, read the value from theta seconds ago */
    int delay = (int)lroundf(s->theta_s / dt_s);
    if (delay >= SIM_DELAY_BUF) delay = SIM_DELAY_BUF - 1;
    if (delay < 0) delay = 0;
    s->ubuf[s->head] = u;
    int idx = s->head - delay;
    if (idx < 0) idx += SIM_DELAY_BUF;
    float u_del = s->ubuf[idx];
    s->head = (s->head + 1) % SIM_DELAY_BUF;

    float k = u_del >= 0.0f ? s->k_heat : s->k_cool;
    float target = s->t_amb_c + k * u_del;
    s->t_c += dt_s / s->tau_s * (target - s->t_c);

    float hs_target = s->t_amb_c + s->k_hs * fabsf(u);
    s->hs_c += dt_s / s->tau_hs_s * (hs_target - s->hs_c);
}

static float noise(sim_plant_t *s) {
    s->rng = s->rng * 1664525u + 1013904223u;          /* LCG */
    float r = (float)(s->rng >> 8) / 16777216.0f;      /* 0..1 */
    return (2.0f * r - 1.0f) * s->noise_c;
}

float sim_plant_read_chamber(sim_plant_t *s) {
    if (s->fault_sensor) return NAN;
    return s->t_c + noise(s);
}

float sim_plant_read_heatsink(sim_plant_t *s) {
    return s->hs_c + (s->fault_heatsink ? 40.0f : 0.0f) + noise(s);
}
