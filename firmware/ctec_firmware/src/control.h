/*
 * Chamber controller: state machine, safety checks and PID.
 *
 *   STOPPED  output off (fan keeps running)
 *   RUNNING  closed loop, PID drives the Peltier towards the setpoint
 *   MANUAL   open loop, fixed output from SET_DRIVE (for step tests)
 *   FAULT    output off, latched until CLEAR_FAULT and the cause is gone
 *
 * Safety checks run every control period in EVERY state.
 */
#ifndef CTEC_CONTROL_H
#define CTEC_CONTROL_H

#include <stdbool.h>
#include <stdint.h>
#include "hw.h"

typedef enum {
    ST_STOPPED = 0,
    ST_RUNNING = 1,
    ST_FAULT   = 2,
    ST_MANUAL  = 3,
} ctrl_state_t;

/* fault bits */
#define F_CHAMBER_SENSOR     (1u << 0)
#define F_HEATSINK_SENSOR    (1u << 1)
#define F_HEATSINK_OVERTEMP  (1u << 2)
#define F_CHAMBER_OVERTEMP   (1u << 3)
#define F_DRIVER_FAULT       (1u << 4)   /* reserved, BTS7960 has no fault pin wired */

typedef struct {
    ctrl_state_t state;
    float    setpoint_c;
    float    manual_pct;
    float    output_pct;      /* applied to the Peltier */
    uint32_t faults;          /* latched */
    uint32_t faults_now;      /* present right now */
    sensors_t sensors;
    float    kp, ki, kd;
} ctrl_status_t;

void control_init(uint32_t now_ms);

/* Called every CONTROL_PERIOD_MS. dt_s is the (simulated) time step. */
void control_tick(uint32_t now_ms, float dt_s);

/* Commands. Return 0 on success, or a short error code string. */
const char *control_set_setpoint(float c);
const char *control_start(void);
void        control_stop(void);
const char *control_set_manual(float pct);
const char *control_clear_fault(void);
void        control_set_pid(float kp, float ki, float kd);

const ctrl_status_t *control_status(void);
const char *control_state_name(ctrl_state_t s);
void        control_fault_names(uint32_t faults, char *buf, int len);

#endif
