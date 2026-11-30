/*
 * Direction logic for the BTS7960 Peltier driver, pure C (testable on a PC).
 *
 * The BTS7960 has two PWM inputs. One direction = PWM on one input while
 * the other input stays at 0. This module decides, from the requested
 * output, which input may be driven and with what duty, so that:
 *   1. never both inputs are non-zero,
 *   2. a reversal always passes through 0,
 *   3. after a reversal the output stays at 0 for TEC holdoff time
 *      (protects the Peltier from fast thermal cycling),
 *   4. tiny outputs inside the deadband become 0.
 */
#ifndef CTEC_TEC_LOGIC_H
#define CTEC_TEC_LOGIC_H

#include <stdint.h>

typedef struct {
    float    max_pct;       /* clamp |output| to this */
    float    deadband_pct;  /* |output| below this -> 0 */
    uint32_t holdoff_ms;    /* time at 0 required before reversing */

    int      dir;           /* -1 cooling, 0 off, +1 heating (currently driven) */
    int      last_dir;      /* last non-zero direction */
    uint32_t zero_since_ms; /* when the output last became 0 */
    float    applied_pct;   /* signed output actually applied */
} tec_logic_t;

void  tec_logic_init(tec_logic_t *t, float max_pct, float deadband_pct,
                     uint32_t holdoff_ms, uint32_t now_ms);

/* Request a signed output (-100..+100 %). Returns the output that may be
 * applied now (same sign convention, possibly 0 or clamped). */
float tec_logic_step(tec_logic_t *t, float request_pct, uint32_t now_ms);

/* Immediate off (safety). */
void  tec_logic_off(tec_logic_t *t, uint32_t now_ms);

#endif
