/*
 * CTEC chamber firmware (Pico 2)
 *
 * Main loop, never blocks:
 *   - feed the watchdog
 *   - handle serial commands
 *   - every CONTROL_PERIOD_MS: read sensors, safety checks, PID, output
 *   - every stream period: print a DATA line
 *
 * Build modes (CMakeLists.txt, CTEC_SIMULATION):
 *   simulation  chamber is a model running on the Pico, for testing at home.
 *               SIM_SPEED n makes simulated time run n times faster.
 *   hardware    real sensors on the CTEC board.
 * The PWM pins GP14 / GP15 / GP12 switch in BOTH modes, so LEDs on them
 * show what the BTS7960 and the fan would receive.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/watchdog.h"

#include "config.h"
#include "control.h"
#include "hw.h"
#include "protocol.h"
#include "tec.h"

bool     g_stream_on = true;
uint32_t g_stream_period_ms = STREAM_PERIOD_MS_DEF;
uint32_t g_time_scale = 1;

int main(void) {
    /* 1. Outputs to a safe state before anything else. */
    tec_init();

    /* 2. Everything else. */
    stdio_init_all();
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);

    hw_init();
    control_init(0);

    watchdog_enable(WATCHDOG_TIMEOUT_MS, true);   /* pause while debugging */

    /* "Logical" time: real time on hardware, sped up in simulation. */
    uint32_t last_real_ms = to_ms_since_boot(get_absolute_time());
    uint64_t logical_ms = 0;
    uint64_t next_control_ms = CONTROL_PERIOD_MS;
    uint64_t next_stream_ms = g_stream_period_ms;
    uint32_t next_blink_real = 0;

    while (true) {
        watchdog_update();
        protocol_poll();

        uint32_t now_real = to_ms_since_boot(get_absolute_time());
        uint32_t elapsed = now_real - last_real_ms;
        last_real_ms = now_real;
        logical_ms += (uint64_t)elapsed * g_time_scale;

        /* Control step. Catch up at most a few steps per loop so a large
         * SIM_SPEED cannot starve the watchdog or the serial port. */
        for (int i = 0; i < 4 && logical_ms >= next_control_ms; i++) {
            control_tick((uint32_t)next_control_ms, CONTROL_PERIOD_MS / 1000.0f);
            next_control_ms += CONTROL_PERIOD_MS;
        }
        if (logical_ms >= next_control_ms + 10 * CONTROL_PERIOD_MS) {
            next_control_ms = logical_ms;        /* too far behind: skip ahead */
        }

        if (g_stream_on && logical_ms >= next_stream_ms) {
            protocol_print_data((float)logical_ms / 1000.0f);
            next_stream_ms = logical_ms + g_stream_period_ms;
        } else if (!g_stream_on) {
            next_stream_ms = logical_ms;
        }

        /* Heartbeat LED: slow blink normally, fast blink in FAULT. */
        if ((int32_t)(now_real - next_blink_real) >= 0) {
            bool fault = control_status()->state == ST_FAULT;
            gpio_put(PICO_DEFAULT_LED_PIN, !gpio_get(PICO_DEFAULT_LED_PIN));
            next_blink_real = now_real + (fault ? 100u : 500u);
        }

        sleep_ms(1);
    }
}
