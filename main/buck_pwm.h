#pragma once

#include "esp_err.h"
#include "driver/mcpwm_prelude.h"

// ─────────────────────────────────────────────
//  Parámetros del buck ASÍNCRONO (lazo abierto)
//  Solo Q1 (high-side). El diodo flyback reemplaza Q2.
// ─────────────────────────────────────────────

// GPIO donde está conectada la compuerta de Q1
#define BUCK_GPIO_HIGH_SIDE       6

// Frecuencia de conmutación
#define BUCK_FREQ_HZ              10000

// Resolución del timer: 10 MHz → 1 tick = 100 ns
// Con FREQ = 10 kHz → período = 10 000 000 / 10 000 = 1000 ticks
// Resolución de duty: 0.1% por tick
#define BUCK_TIMER_RESOLUTION_HZ  10000000

// Duty cycle máximo permitido (en ticks)
// 1000 ticks = 100%, ajusta según tu diseño
#define DUTY_MAX  900   // 90% — margen de seguridad
#define DUTY_MIN  0

// ─────────────────────────────────────────────
//  Handle del módulo
// ─────────────────────────────────────────────
typedef struct {
    mcpwm_timer_handle_t  timer;
    mcpwm_oper_handle_t   operator;
    mcpwm_cmpr_handle_t   comparator;
    mcpwm_gen_handle_t    gen_high;
} buck_pwm_t;

// ─────────────────────────────────────────────
//  API pública
// ─────────────────────────────────────────────
esp_err_t buck_pwm_init(buck_pwm_t *ctx);
esp_err_t buck_pwm_start(buck_pwm_t *ctx);
esp_err_t buck_pwm_stop(buck_pwm_t *ctx);
esp_err_t buck_pwm_set_duty(buck_pwm_t *ctx, float duty_pct);
esp_err_t buck_pwm_set_duty_ticks(buck_pwm_t *ctx, uint32_t ticks);
