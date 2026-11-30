/*
 * PID controller, pure C (no Pico dependencies, also builds on a PC).
 *
 * - Derivative acts on the measurement, not the error, so a setpoint
 *   step does not cause a derivative kick.
 * - The derivative term is low-pass filtered (sensor noise).
 * - Anti-windup: the integrator stops growing while the output is
 *   saturated in the same direction as the error.
 */
#ifndef CTEC_PID_H
#define CTEC_PID_H

#include <stdbool.h>

typedef struct {
    /* tuning */
    float kp;          /* % per degC          */
    float ki;          /* % per (degC * s)    */
    float kd;          /* % per (degC / s)    */
    float d_tau_s;     /* derivative filter time constant */
    float out_min;     /* e.g. -100 %         */
    float out_max;     /* e.g. +100 %         */

    /* state */
    float i_term;      /* integral contribution, already in %    */
    float d_term;      /* filtered derivative contribution, in % */
    float prev_meas;
    bool  primed;      /* false until the first update after reset */
} pid_ctrl_t;

void  pid_init(pid_ctrl_t *p, float kp, float ki, float kd,
               float d_tau_s, float out_min, float out_max);
void  pid_set_gains(pid_ctrl_t *p, float kp, float ki, float kd);
void  pid_reset(pid_ctrl_t *p);

/* One controller step. dt_s = time since the last call, in seconds.
 * Returns the output, clamped to [out_min, out_max]. */
float pid_update(pid_ctrl_t *p, float setpoint, float measurement, float dt_s);

#endif
