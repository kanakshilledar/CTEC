#include "pid.h"

static float clampf(float x, float lo, float hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}

void pid_init(pid_ctrl_t *p, float kp, float ki, float kd,
              float d_tau_s, float out_min, float out_max) {
    p->kp = kp;
    p->ki = ki;
    p->kd = kd;
    p->d_tau_s = d_tau_s;
    p->out_min = out_min;
    p->out_max = out_max;
    pid_reset(p);
}

void pid_set_gains(pid_ctrl_t *p, float kp, float ki, float kd) {
    /* Keep the integral as it is: changing gains while running
     * should not make the output jump to zero. */
    p->kp = kp;
    p->ki = ki;
    p->kd = kd;
    p->i_term = clampf(p->i_term, p->out_min, p->out_max);
}

void pid_reset(pid_ctrl_t *p) {
    p->i_term = 0.0f;
    p->d_term = 0.0f;
    p->prev_meas = 0.0f;
    p->primed = false;
}

float pid_update(pid_ctrl_t *p, float setpoint, float measurement, float dt_s) {
    if (dt_s <= 0.0f) dt_s = 1e-3f;

    if (!p->primed) {               /* first call: no history for D yet */
        p->prev_meas = measurement;
        p->d_term = 0.0f;
        p->primed = true;
    }

    const float error = setpoint - measurement;

    /* P */
    const float p_term = p->kp * error;

    /* D on measurement, first-order low-pass filtered */
    const float d_raw = -p->kd * (measurement - p->prev_meas) / dt_s;
    const float alpha = dt_s / (p->d_tau_s + dt_s);
    p->d_term += alpha * (d_raw - p->d_term);
    p->prev_meas = measurement;

    /* I with conditional integration (anti-windup) */
    const float u_without_i_change = p_term + p->i_term + p->d_term;
    const bool sat_high = u_without_i_change >= p->out_max && error > 0.0f;
    const bool sat_low  = u_without_i_change <= p->out_min && error < 0.0f;
    if (!sat_high && !sat_low) {
        p->i_term += p->ki * error * dt_s;
        p->i_term = clampf(p->i_term, p->out_min, p->out_max);
    }

    return clampf(p_term + p->i_term + p->d_term, p->out_min, p->out_max);
}
