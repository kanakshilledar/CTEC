#include "tec.h"
#include "tec_logic.h"
#include "config.h"
#include "pinout.h"

#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"

static tec_logic_t logic;
static uint16_t tec_wrap, fan_wrap;
static float fan_pct;

#if TEC_HEAT_IS_RPWM
#define PIN_HEAT  PIN_TEC_RPWM
#define PIN_COOL  PIN_TEC_LPWM
#else
#define PIN_HEAT  PIN_TEC_LPWM
#define PIN_COOL  PIN_TEC_RPWM
#endif

/* Drive the pin low as a plain GPIO first, so it is never floating. */
static void pin_low(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, 0);
}

/* Configure the PWM slice of `pin` for `freq_hz`, level 0, and hand the
 * pin over to the PWM block. Returns the wrap value. */
static uint16_t pwm_pin_init(uint pin, uint32_t freq_hz) {
    uint slice = pwm_gpio_to_slice_num(pin);
    uint32_t wrap = clock_get_hz(clk_sys) / freq_hz - 1;  /* 150 MHz / 20 kHz - 1 = 7499 */
    pwm_set_clkdiv(slice, 1.0f);
    pwm_set_wrap(slice, (uint16_t)wrap);
    pwm_set_gpio_level(pin, 0);
    pwm_set_enabled(slice, true);
    gpio_set_function(pin, GPIO_FUNC_PWM);
    return (uint16_t)wrap;
}

static uint16_t pct_to_level(float pct, uint16_t wrap) {
    if (pct <= 0.0f) return 0;
    if (pct >= 100.0f) return (uint16_t)(wrap + 1);    /* constantly high */
    return (uint16_t)(pct / 100.0f * (float)(wrap + 1));
}

void tec_init(void) {
    pin_low(PIN_TEC_RPWM);
    pin_low(PIN_TEC_LPWM);
    pin_low(PIN_FAN_PWM);

    /* RPWM and LPWM share slice 7: one frequency, two independent levels. */
    tec_wrap = pwm_pin_init(PIN_TEC_RPWM, TEC_PWM_HZ);
    (void)pwm_pin_init(PIN_TEC_LPWM, TEC_PWM_HZ);
    fan_wrap = pwm_pin_init(PIN_FAN_PWM, FAN_PWM_HZ);

    tec_logic_init(&logic, TEC_MAX_PCT, TEC_DEADBAND_PCT,
                   TEC_REVERSE_HOLDOFF_MS, 0);
    fan_pct = 0.0f;
}

static void write_outputs(float applied) {
    if (applied > 0.0f) {
        pwm_set_gpio_level(PIN_COOL, 0);                       /* other side first */
        pwm_set_gpio_level(PIN_HEAT, pct_to_level(applied, tec_wrap));
    } else if (applied < 0.0f) {
        pwm_set_gpio_level(PIN_HEAT, 0);
        pwm_set_gpio_level(PIN_COOL, pct_to_level(-applied, tec_wrap));
    } else {
        pwm_set_gpio_level(PIN_HEAT, 0);
        pwm_set_gpio_level(PIN_COOL, 0);
    }
}

float tec_set(float request_pct, uint32_t now_ms) {
    float applied = tec_logic_step(&logic, request_pct, now_ms);
    write_outputs(applied);
    return applied;
}

void tec_off(uint32_t now_ms) {
    tec_logic_off(&logic, now_ms);
    write_outputs(0.0f);
}

float tec_applied(void) {
    return logic.applied_pct;
}

void fan_set(float pct) {
    if (pct < 0.0f) pct = 0.0f;
    if (pct > 100.0f) pct = 100.0f;
    fan_pct = pct;
    pwm_set_gpio_level(PIN_FAN_PWM, pct_to_level(pct, fan_wrap));
}

float fan_get(void) {
    return fan_pct;
}
