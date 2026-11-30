/*
 * CTEC firmware configuration: limits, timing and defaults.
 *
 * Values marked TODO are placeholders until the team confirms them.
 */
#ifndef CTEC_CONFIG_H
#define CTEC_CONFIG_H

#define CTEC_FW_VERSION         "0.2.0"

/* ---------------- Timing ---------------- */
#define CONTROL_PERIOD_MS       1000u   /* PID update period (chamber is slow) */
#define STREAM_PERIOD_MS_DEF    1000u   /* default DATA line period */
#define WATCHDOG_TIMEOUT_MS     2000u   /* reboot if the main loop hangs */

/* ---------------- Setpoint ---------------- */
#define SETPOINT_MIN_C          (-40.0f)
#define SETPOINT_MAX_C          (85.0f)
#define SETPOINT_DEFAULT_C      (25.0f)

/* ---------------- Peltier output ---------------- */
#define TEC_PWM_HZ              20000u  /* BTS7960 allows up to 25 kHz */
#ifdef CTEC_SIMULATION
#define TEC_MAX_PCT             100.0f
#else
#define TEC_MAX_PCT             50.0f   /* TODO: raise after Peltier current is checked */
#endif
#define TEC_DEADBAND_PCT        2.0f    /* |output| below this -> 0, avoids flipping direction */
#define TEC_REVERSE_HOLDOFF_MS  5000u   /* min time at 0 before reversing heat <-> cool */

/* Which BTS7960 input heats the chamber. Depends on the Peltier wiring:
 * MUST be checked in the lab (+20 % output -> temperature must rise). */
#define TEC_HEAT_IS_RPWM        1

/* ---------------- Fan ---------------- */
#define FAN_PWM_HZ              25000u
#define FAN_DEFAULT_PCT         100.0f  /* fan stays on in every state */

/* ---------------- Safety limits ---------------- */
#define CHAMBER_MAX_C           90.0f   /* above -> CHAMBER_OVERTEMP */
#define CHAMBER_MIN_C           (-45.0f)/* below -> treated as sensor fault */
#define HEATSINK_MAX_C          65.0f   /* TODO: confirm with hardware team */
#define SENSOR_BAD_READS_MAX    3       /* consecutive bad reads before CHAMBER_SENSOR fault */

/* Optional hardware. 1 = driver used and sensor checked. */
#define HAVE_HEATSINK_SENSOR    1       /* DS18B20 on GP6, works (2026-11-30). TODO: final position on the hot heatsink */
#define HAVE_HUMIDITY_SENSOR    1       /* BME280 on I2C0, works (2026-11-30) */
#define HAVE_DOOR_SWITCH        1       /* reed switch on GP2, reported only, no control action yet */

/* ---------------- MAX31865 / PT1000 ----------------
 * Adafruit board, jumpered for 2-wire (orange loops on the terminal).
 * Jiachen's driver: continuous conversion, 50 Hz filter, 2/4-wire mode. */
#define RTD_NOMINAL_OHM         1000.0f /* PT1000 */
#define RTD_REF_OHM             4300.0f /* reference resistor on the PT1000 board */

/* ---------------- Default PID gains ----------------
 * Starting values tuned on the simulated chamber (see tests/host_test.c).
 * Units: output in %, error in degC, time in s. */
#define PID_KP_DEF              12.0f
#define PID_KI_DEF              0.035f
#define PID_KD_DEF              0.0f
#define PID_D_FILTER_TAU_S      20.0f   /* low-pass on the derivative term */

#endif
