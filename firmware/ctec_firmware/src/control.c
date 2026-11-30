#include "control.h"
#include "pid.h"
#include "tec.h"
#include "config.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static ctrl_status_t st;
static pid_ctrl_t pid;
static int bad_reads;
static int hs_bad_reads;
static uint32_t now_cached;

void control_init(uint32_t now_ms) {
    memset(&st, 0, sizeof(st));
    st.state = ST_STOPPED;
    st.setpoint_c = SETPOINT_DEFAULT_C;
    st.kp = PID_KP_DEF;
    st.ki = PID_KI_DEF;
    st.kd = PID_KD_DEF;
    pid_init(&pid, st.kp, st.ki, st.kd, PID_D_FILTER_TAU_S,
             -TEC_MAX_PCT, TEC_MAX_PCT);
    bad_reads = 0;
    hs_bad_reads = 0;
    now_cached = now_ms;
    tec_off(now_ms);
    fan_set(FAN_DEFAULT_PCT);
    hw_read(&st.sensors);         /* valid readings before the first tick */
}

/* Which fault conditions are present right now. */
static uint32_t check_safety(const sensors_t *s) {
    uint32_t f = 0;

    if (!s->chamber_ok) {
        if (++bad_reads >= SENSOR_BAD_READS_MAX) f |= F_CHAMBER_SENSOR;
    } else {
        bad_reads = 0;
        if (s->chamber_c > CHAMBER_MAX_C) f |= F_CHAMBER_OVERTEMP;
        if (s->chamber_c < CHAMBER_MIN_C) f |= F_CHAMBER_SENSOR;
    }

#if HAVE_HEATSINK_SENSOR || defined(CTEC_SIMULATION)
    /* Same rule as the chamber: one bad 1-Wire read is not a fault. */
    if (!s->heatsink_ok) {
        if (++hs_bad_reads >= SENSOR_BAD_READS_MAX) f |= F_HEATSINK_SENSOR;
    } else {
        hs_bad_reads = 0;
        if (s->heatsink_c > HEATSINK_MAX_C) f |= F_HEATSINK_OVERTEMP;
    }
#endif
    return f;
}

static void enter_fault(uint32_t now_ms) {
    st.state = ST_FAULT;
    tec_off(now_ms);
    st.output_pct = 0.0f;
    fan_set(100.0f);              /* keep cooling the heatsink */
}

void control_tick(uint32_t now_ms, float dt_s) {
    now_cached = now_ms;
    hw_read(&st.sensors);

    st.faults_now = check_safety(&st.sensors);
    if (st.faults_now) {
        st.faults |= st.faults_now;       /* latch */
        if (st.state != ST_FAULT) enter_fault(now_ms);
    }

    float request = 0.0f;
    switch (st.state) {
    case ST_RUNNING:
        /* A single bad reading (before it becomes a fault) must not
         * reach the PID: NaN would poison the integrator. */
        request = st.sensors.chamber_ok
                ? pid_update(&pid, st.setpoint_c, st.sensors.chamber_c, dt_s)
                : 0.0f;
        break;
    case ST_MANUAL:
        request = st.manual_pct;
        break;
    case ST_STOPPED:
    case ST_FAULT:
    default:
        request = 0.0f;
        break;
    }

    if (st.state == ST_FAULT || st.state == ST_STOPPED) {
        tec_off(now_ms);
        st.output_pct = 0.0f;
    } else {
        st.output_pct = tec_set(request, now_ms);
    }

    /* advance the simulated chamber with what was actually applied */
    hw_sim_advance(st.output_pct, dt_s);
}

const char *control_set_setpoint(float c) {
    if (isnan(c) || c < SETPOINT_MIN_C || c > SETPOINT_MAX_C) return "RANGE";
    st.setpoint_c = c;
    return 0;
}

const char *control_start(void) {
    if (st.state == ST_FAULT) return "FAULT_ACTIVE";
    if (st.state != ST_RUNNING) {
        pid_reset(&pid);          /* fresh start, no old integral */
        st.state = ST_RUNNING;
    }
    return 0;
}

void control_stop(void) {
    if (st.state == ST_FAULT) return;     /* stays latched; output is already off */
    st.state = ST_STOPPED;
    tec_off(now_cached);
    st.output_pct = 0.0f;
}

const char *control_set_manual(float pct) {
    if (st.state == ST_FAULT) return "FAULT_ACTIVE";
    if (isnan(pct) || pct < -100.0f || pct > 100.0f) return "RANGE";
    st.manual_pct = pct;
    st.state = ST_MANUAL;
    return 0;
}

const char *control_clear_fault(void) {
    if (st.state != ST_FAULT) return 0;
    if (st.faults_now) return "FAULT_STILL_PRESENT";
    st.faults = 0;
    st.state = ST_STOPPED;                /* never restarts on its own */
    return 0;
}

void control_set_pid(float kp, float ki, float kd) {
    st.kp = kp; st.ki = ki; st.kd = kd;
    pid_set_gains(&pid, kp, ki, kd);
}

const ctrl_status_t *control_status(void) {
    return &st;
}

const char *control_state_name(ctrl_state_t s) {
    switch (s) {
    case ST_STOPPED: return "STOPPED";
    case ST_RUNNING: return "RUNNING";
    case ST_FAULT:   return "FAULT";
    case ST_MANUAL:  return "MANUAL";
    }
    return "?";
}

void control_fault_names(uint32_t f, char *buf, int len) {
    static const char *names[] = {
        "CHAMBER_SENSOR", "HEATSINK_SENSOR", "HEATSINK_OVERTEMP",
        "CHAMBER_OVERTEMP", "DRIVER_FAULT",
    };
    int n = 0;
    buf[0] = '\0';
    for (int i = 0; i < 5; i++) {
        if (f & (1u << i)) {
            n += snprintf(buf + n, len - n, "%s%s", n ? "," : "", names[i]);
            if (n >= len) break;
        }
    }
    if (n == 0) snprintf(buf, len, "NONE");
}
