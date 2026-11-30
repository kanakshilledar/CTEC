/*
 * PC-side tests for the pure-C parts of the firmware:
 *   1. BTS7960 direction logic: never both sides, reversal through 0, holdoff
 *   2. Closed loop: PID + direction logic + simulated chamber
 *
 * Build and run (from the ctec_firmware folder):
 *   gcc -O2 -Wall -Wextra -Isrc tests/host_test.c src/pid.c src/tec_logic.c \
 *       src/sim_plant.c -lm -o host_test && ./host_test
 * Writes closed_loop.csv for plotting.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "config.h"
#include "pid.h"
#include "sim_plant.h"
#include "tec_logic.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("  FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* ---------------------------------------------------------------- 2 */
static void test_tec_logic(void) {
    printf("[1] BTS7960 direction logic\n");
    tec_logic_t t;
    tec_logic_init(&t, 100.0f, 2.0f, 5000, 0);

    float out;
    out = tec_logic_step(&t, 50.0f, 1000);
    CHECK(out == 50.0f, "heating should start immediately, got %.1f", out);

    out = tec_logic_step(&t, 1.0f, 2000);
    CHECK(out == 0.0f, "inside deadband should be 0, got %.1f", out);

    out = tec_logic_step(&t, 30.0f, 3000);
    CHECK(out == 30.0f, "same direction again should be allowed at once, got %.1f", out);

    out = tec_logic_step(&t, -40.0f, 4000);
    CHECK(out == 0.0f, "reversal must pass through 0, got %.1f", out);

    out = tec_logic_step(&t, -40.0f, 6000);
    CHECK(out == 0.0f, "reversal within holdoff must stay 0, got %.1f", out);

    out = tec_logic_step(&t, -40.0f, 9000);
    CHECK(out == -40.0f, "reversal after holdoff should be allowed, got %.1f", out);

    out = tec_logic_step(&t, 250.0f, 9500);
    CHECK(out == 0.0f, "cool -> heat must pass through 0, got %.1f", out);

    out = tec_logic_step(&t, NAN, 20000);
    CHECK(out == 0.0f, "NaN request must give 0, got %.1f", out);

    out = tec_logic_step(&t, 250.0f, 30000);
    CHECK(out == 100.0f, "output must be clamped to max, got %.1f", out);

    /* random fuzz: the applied sign may never flip without a 0 in between,
     * and a flip must come >= holdoff after the last non-zero output */
    tec_logic_init(&t, 100.0f, 2.0f, 5000, 0);
    srand(1);
    int prev_sign = 0, last_nonzero_sign = 0;
    uint32_t zero_since = 0;
    for (uint32_t ms = 0; ms < 2000000; ms += 100) {
        float req = (float)(rand() % 201 - 100);
        out = tec_logic_step(&t, req, ms);
        int sign = out > 0 ? 1 : (out < 0 ? -1 : 0);
        CHECK(!(prev_sign != 0 && sign != 0 && sign != prev_sign),
              "direct reversal at %u ms", (unsigned)ms);
        if (sign != 0 && last_nonzero_sign != 0 && sign != last_nonzero_sign)
            CHECK(ms - zero_since >= 5000, "reversal after only %u ms at 0",
                  (unsigned)(ms - zero_since));
        if (sign == 0 && prev_sign != 0) zero_since = ms;
        if (sign != 0) last_nonzero_sign = sign;
        prev_sign = sign;
        if (failures > 5) break;
    }
    printf("  %s\n", failures ? "see failures above" : "all direction rules hold (20000 random steps)");
}

/* ---------------------------------------------------------------- 3 */
typedef struct { float sp; float t_start; } step_t;

static void test_closed_loop(void) {
    printf("[2] Closed loop on the simulated chamber (Kp=%.2f Ki=%.4f Kd=%.2f)\n",
           PID_KP_DEF, PID_KI_DEF, PID_KD_DEF);

    sim_plant_t plant;
    sim_plant_default(&plant);
    pid_ctrl_t pid;
    pid_init(&pid, PID_KP_DEF, PID_KI_DEF, PID_KD_DEF, PID_D_FILTER_TAU_S, -100.0f, 100.0f);
    tec_logic_t tec;
    tec_logic_init(&tec, 100.0f, TEC_DEADBAND_PCT, TEC_REVERSE_HOLDOFF_MS, 0);

    const step_t steps[] = {
        {40.0f, 0}, {60.0f, 5400}, {10.0f, 10800}, {-5.0f, 18000}, {25.0f, 25200},
    };
    const int n_steps = sizeof steps / sizeof steps[0];
    const float end_s = 32400;
    const float dt = CONTROL_PERIOD_MS / 1000.0f;

    FILE *csv = fopen("closed_loop.csv", "w");
    fprintf(csv, "time_s,setpoint_c,temp_c,output_pct\n");

    int k = 0;
    float sp = steps[0].sp, start_temp = plant.t_c;
    float peak_dev = 0, settle_time = -1, last_out_of_band = 0;
    float ss_err_sum = 0; int ss_n = 0;

    for (float t = 0; t <= end_s; t += dt) {
        if (k + 1 < n_steps && t >= steps[k + 1].t_start) {
            /* report the finished step */
            printf("  %5.1f -> %5.1f degC: overshoot %.2f degC, within +-1 degC after %5.0f s, "
                   "mean error last 10 min %+.3f degC\n", start_temp, sp, peak_dev,
                   settle_time, ss_n ? ss_err_sum / ss_n : NAN);
            CHECK(settle_time >= 0, "step to %.1f never settled", sp);
            CHECK(peak_dev < 2.0f, "overshoot %.2f too large on step to %.1f", peak_dev, sp);
            k++;
            start_temp = plant.t_c;
            sp = steps[k].sp;
            peak_dev = 0; settle_time = -1; last_out_of_band = t;
            ss_err_sum = 0; ss_n = 0;
        }

        float meas = sim_plant_read_chamber(&plant);
        float req = pid_update(&pid, sp, meas, dt);
        float out = tec_logic_step(&tec, req, (uint32_t)(t * 1000.0f));
        sim_plant_step(&plant, out, dt);

        float dev = (sp > start_temp) ? plant.t_c - sp : sp - plant.t_c;  /* past the target */
        if (dev > peak_dev) peak_dev = dev;
        if (fabsf(plant.t_c - sp) > 1.0f) { last_out_of_band = t; settle_time = -1; }
        else if (settle_time < 0) settle_time = t - steps[k].t_start;
        (void)last_out_of_band;

        float next_t = (k + 1 < n_steps) ? steps[k + 1].t_start : end_s;
        if (t > next_t - 600) { ss_err_sum += plant.t_c - sp; ss_n++; }

        fprintf(csv, "%.0f,%.2f,%.3f,%.1f\n", t, sp, plant.t_c, out);
    }
    printf("  %5.1f -> %5.1f degC: overshoot %.2f degC, within +-1 degC after %5.0f s, "
           "mean error last 10 min %+.3f degC\n", start_temp, sp, peak_dev,
           settle_time, ss_n ? ss_err_sum / ss_n : NAN);
    fclose(csv);
}

int main(void) {
    test_tec_logic();
    test_closed_loop();
    printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED",
           failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
