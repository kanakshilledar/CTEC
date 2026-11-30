/*
 * Peltier (BTS7960) and fan outputs.
 *
 * tec_set() goes through tec_logic, so the direction rules always apply.
 * In simulation builds the same code runs: the PWM pins still switch,
 * so LEDs on GP14 / GP15 / GP12 show what the real driver would get.
 */
#ifndef CTEC_TEC_H
#define CTEC_TEC_H

#include <stdint.h>

void  tec_init(void);                         /* call first in main(): outputs OFF */
float tec_set(float request_pct, uint32_t now_ms); /* returns applied output */
void  tec_off(uint32_t now_ms);               /* immediate off */
float tec_applied(void);                      /* signed output currently applied */

void  fan_set(float pct);                     /* 0..100 % */
float fan_get(void);

#endif
