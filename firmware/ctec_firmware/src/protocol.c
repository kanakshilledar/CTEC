#include "protocol.h"
#include "control.h"
#include "hw.h"
#include "config.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "pico/stdlib.h"
#include "hardware/watchdog.h"

static char line[PROTO_LINE_MAX + 1];
static int  len;
static bool overflow;

/* ---------- helpers ---------- */

static bool parse_float(const char *s, float *out) {
    char *end;
    if (!s || !*s) return false;
    float v = strtof(s, &end);
    while (*end == ' ') end++;
    if (end == s || *end != '\0' || isnan(v) || isinf(v)) return false;
    *out = v;
    return true;
}

static void reply_result(const char *err, const char *ok_fmt, float v) {
    if (err) printf("ERR %s\n", err);
    else     printf(ok_fmt, v);
}

/* Old host scripts (software/log.py) send just the setpoint in hundredths
 * of a degree, e.g. "2350" for 23.50 degC, and expect "OK <value>" / "NOK".
 * Kept so those scripts keep working. It only sets the setpoint. */
static bool is_legacy_setpoint(const char *s) {
    if (*s == '-') s++;
    if (!*s) return false;
    for (; *s; s++) if (!isdigit((unsigned char)*s)) return false;
    return true;
}

static void cmd_help(void) {
    printf("OK HELP PING GET_INFO SET_TEMP <c> GET_TEMP START STOP GET_STATUS "
           "SET_PID <kp> <ki> <kd> GET_PID STREAM ON|OFF|<ms> CLEAR_FAULT "
           "SET_DRIVE <pct>"
#ifdef CTEC_SIMULATION
           " SIM_SPEED <n> SIM_FAULT SENSOR|HEATSINK|NONE SIM_AMBIENT <c> "
           "SIM_MODEL <k_heat> <k_cool> <tau_s> <theta_s> SIM_RESET"
#endif
           "\n");
}

static void cmd_status(void) {
    const ctrl_status_t *s = control_status();
    const sensors_t *x = &s->sensors;
    char faults[96];
    control_fault_names(s->faults, faults, sizeof faults);
    printf("OK STATUS state=%s sp=%.2f out=%.1f faults=%s | "
           "pt1000=%.2f%s%s bme=%.2f/%.1f%%%s%s ds18b20=%.2f%s%s door=%s\n",
           control_state_name(s->state), s->setpoint_c, s->output_pct, faults,
           x->chamber_c, *x->chamber_err ? ":" : "", x->chamber_err,
           x->bme_temp_c, x->humidity_pct, *x->bme_err ? ":" : "", x->bme_err,
           x->heatsink_c, *x->heatsink_err ? ":" : "", x->heatsink_err,
           x->door_raw < 0 ? "OFF" : (x->door_open ? "OPEN" : "CLOSED"));
}

/* ---------- dispatcher ---------- */

static void handle_line(char *l) {
    /* trim */
    while (*l == ' ') l++;
    int n = (int)strlen(l);
    while (n > 0 && (l[n - 1] == ' ' || l[n - 1] == '\r')) l[--n] = '\0';
    if (n == 0) return;

    if (is_legacy_setpoint(l)) {
        float c = (float)atol(l) / 100.0f;
        if (control_set_setpoint(c)) printf("NOK\n");
        else                         printf("OK %f\n", c);
        return;
    }

    /* split "NAME args..." */
    char *cmd = l;
    char *arg = strchr(l, ' ');
    if (arg) { *arg++ = '\0'; while (*arg == ' ') arg++; }
    else     arg = l + n;          /* empty string */

    const ctrl_status_t *s = control_status();
    float v;

    if (!strcasecmp(cmd, "PING")) {
        printf("OK PONG\n");
    } else if (!strcasecmp(cmd, "HELP")) {
        cmd_help();
    } else if (!strcasecmp(cmd, "GET_INFO")) {
        printf("OK INFO fw=%s mode=%s board=pico2 last_reset=%s\n",
               CTEC_FW_VERSION, hw_mode_name(),
               watchdog_caused_reboot() ? "WATCHDOG" : "NORMAL");
    } else if (!strcasecmp(cmd, "SET_TEMP")) {
        if (!parse_float(arg, &v)) printf("ERR BAD_ARG\n");
        else reply_result(control_set_setpoint(v), "OK SET_TEMP %.2f\n", v);
    } else if (!strcasecmp(cmd, "GET_TEMP")) {
        printf("OK TEMP %.3f SP %.2f\n", s->sensors.chamber_c, s->setpoint_c);
    } else if (!strcasecmp(cmd, "START")) {
        const char *e = control_start();
        if (e) printf("ERR %s\n", e); else printf("OK START\n");
    } else if (!strcasecmp(cmd, "STOP")) {
        control_stop();
        printf("OK STOP\n");
    } else if (!strcasecmp(cmd, "GET_STATUS")) {
        cmd_status();
    } else if (!strcasecmp(cmd, "SET_PID")) {
        float kp, ki, kd;
        if (sscanf(arg, "%f %f %f", &kp, &ki, &kd) != 3 || kp < 0 || ki < 0 || kd < 0) {
            printf("ERR BAD_ARG kp ki kd\n");
        } else {
            control_set_pid(kp, ki, kd);
            printf("OK PID %.4f %.5f %.4f\n", kp, ki, kd);
        }
    } else if (!strcasecmp(cmd, "GET_PID")) {
        printf("OK PID %.4f %.5f %.4f\n", s->kp, s->ki, s->kd);
    } else if (!strcasecmp(cmd, "STREAM")) {
        if (!strcasecmp(arg, "ON"))       g_stream_on = true;
        else if (!strcasecmp(arg, "OFF")) g_stream_on = false;
        else if (parse_float(arg, &v) && v >= 100.0f && v <= 60000.0f) {
            g_stream_period_ms = (uint32_t)v;
            g_stream_on = true;
        } else { printf("ERR BAD_ARG ON|OFF|100..60000\n"); return; }
        printf("OK STREAM %s %lu\n", g_stream_on ? "ON" : "OFF",
               (unsigned long)g_stream_period_ms);
    } else if (!strcasecmp(cmd, "CLEAR_FAULT")) {
        const char *e = control_clear_fault();
        if (e) printf("ERR %s\n", e); else printf("OK CLEAR_FAULT\n");
    } else if (!strcasecmp(cmd, "SET_DRIVE")) {
        /* Open-loop output for step tests. Not in protocol v1.0 yet. */
        if (!parse_float(arg, &v)) printf("ERR BAD_ARG\n");
        else reply_result(control_set_manual(v), "OK SET_DRIVE %.1f\n", v);
#ifdef CTEC_SIMULATION
    } else if (!strcasecmp(cmd, "SIM_SPEED")) {
        if (!parse_float(arg, &v) || v < 1.0f || v > 200.0f) printf("ERR BAD_ARG 1..200\n");
        else { g_time_scale = (uint32_t)v; printf("OK SIM_SPEED %lu\n", (unsigned long)g_time_scale); }
#endif
    } else {
        char reply[96];
        if (hw_sim_command(cmd, arg, reply, sizeof reply)) printf("%s\n", reply);
        else printf("ERR UNKNOWN_CMD %s\n", cmd);
    }
}

/* ---------- input ---------- */

void protocol_poll(void) {
    for (int guard = 0; guard < 256; guard++) {      /* bounded: never block */
        int c = getchar_timeout_us(0);
        if (c == PICO_ERROR_TIMEOUT) return;
        if (c == '\n') {
            if (overflow) printf("ERR LINE_TOO_LONG\n");
            else { line[len] = '\0'; handle_line(line); }
            len = 0;
            overflow = false;
        } else if (len < PROTO_LINE_MAX) {
            line[len++] = (char)c;
        } else {
            overflow = true;
        }
    }
}

/* Three lines per period:
 *   DATA:<PT1000>,<BME280 temp>,<BME280 RH>,<DS18B20>      (NA = no valid reading)
 *   DOOR:<0|1>
 *   CTRL:<setpoint>,<output_pct>,<state>,<faults>,<time_s>
 * DATA and DOOR are exactly Jiachen's format, so software/log.py works
 * unchanged. CTRL carries the controller state; tools/run_test.py reads both. */
static void print_value(float v, bool ok) {
    if (ok && !isnan(v)) printf("%.2f", v);
    else printf("NA");
}

void protocol_print_data(float t_s) {
    const ctrl_status_t *s = control_status();
    const sensors_t *x = &s->sensors;
    printf("DATA:");
    print_value(x->chamber_c, x->chamber_ok);   printf(",");
    print_value(x->bme_temp_c, x->bme_ok);      printf(",");
    print_value(x->humidity_pct, x->bme_ok);    printf(",");
    print_value(x->heatsink_c, x->heatsink_ok); printf("\n");
    if (x->door_raw >= 0) printf("DOOR:%d\n", x->door_raw);
    printf("CTRL:%.2f,%.1f,%d,%lu,%.1f\n",
           s->setpoint_c, s->output_pct, (int)s->state,
           (unsigned long)s->faults, t_s);
}
