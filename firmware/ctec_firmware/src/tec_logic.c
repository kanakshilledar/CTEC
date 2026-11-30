#include "tec_logic.h"
#include <math.h>

void tec_logic_init(tec_logic_t *t, float max_pct, float deadband_pct,
                    uint32_t holdoff_ms, uint32_t now_ms) {
    t->max_pct = max_pct;
    t->deadband_pct = deadband_pct;
    t->holdoff_ms = holdoff_ms;
    t->dir = 0;
    t->last_dir = 0;
    t->zero_since_ms = now_ms;
    t->applied_pct = 0.0f;
}

void tec_logic_off(tec_logic_t *t, uint32_t now_ms) {
    if (t->dir != 0) t->zero_since_ms = now_ms;
    t->dir = 0;
    t->applied_pct = 0.0f;
}

float tec_logic_step(tec_logic_t *t, float req, uint32_t now_ms) {
    if (isnan(req)) req = 0.0f;
    if (req >  t->max_pct) req =  t->max_pct;
    if (req < -t->max_pct) req = -t->max_pct;
    if (fabsf(req) < t->deadband_pct) req = 0.0f;

    const int want = req > 0.0f ? 1 : (req < 0.0f ? -1 : 0);

    /* Leaving the current direction (to 0 or to the opposite side):
     * go to 0 first. */
    if (t->dir != 0 && want != t->dir) {
        tec_logic_off(t, now_ms);
    }

    if (t->dir == 0) {
        if (want == 0) {
            t->applied_pct = 0.0f;
            return 0.0f;
        }
        /* Starting again in the opposite direction: wait for the holdoff. */
        if (t->last_dir != 0 && want != t->last_dir &&
            (uint32_t)(now_ms - t->zero_since_ms) < t->holdoff_ms) {
            t->applied_pct = 0.0f;
            return 0.0f;
        }
        t->dir = want;
        t->last_dir = want;
    }

    t->applied_pct = req;
    return req;
}
