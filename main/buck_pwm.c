#include "buck_pwm.h"
#include "esp_log.h"

static const char *TAG = "buck_pwm";

// ─────────────────────────────────────────────────────────────────────────────
//  duty_pct_to_ticks
//  Convierte porcentaje (0-100) a ticks del timer.
//
//  período = RESOLUTION / FREQ = 10 000 000 / 10 000 = 1000 ticks
//  duty 50% → 500 ticks
// ─────────────────────────────────────────────────────────────────────────────
static uint32_t duty_pct_to_ticks(float duty_pct) {
    uint32_t period_ticks = BUCK_TIMER_RESOLUTION_HZ / BUCK_FREQ_HZ;
    return (uint32_t)(period_ticks * duty_pct / 100.0f);
}

// ─────────────────────────────────────────────────────────────────────────────
//  PASO 1: Timer
// ─────────────────────────────────────────────────────────────────────────────
static esp_err_t init_timer(buck_pwm_t *ctx) {
    mcpwm_timer_config_t timer_cfg = {
        .group_id      = 0,
        .clk_src       = MCPWM_TIMER_CLK_SRC_DEFAULT,
        .resolution_hz = BUCK_TIMER_RESOLUTION_HZ,
        .count_mode    = MCPWM_TIMER_COUNT_MODE_UP,
        .period_ticks  = BUCK_TIMER_RESOLUTION_HZ / BUCK_FREQ_HZ,
    };
    esp_err_t ret = mcpwm_new_timer(&timer_cfg, &ctx->timer);
    if (ret != ESP_OK) ESP_LOGE(TAG, "Timer: %s", esp_err_to_name(ret));
    return ret;
}

// ─────────────────────────────────────────────────────────────────────────────
//  PASO 2: Operador
// ─────────────────────────────────────────────────────────────────────────────
static esp_err_t init_operator(buck_pwm_t *ctx) {
    mcpwm_operator_config_t oper_cfg = { .group_id = 0 };
    esp_err_t ret = mcpwm_new_operator(&oper_cfg, &ctx->operator);
    if (ret != ESP_OK) { ESP_LOGE(TAG, "Operador: %s", esp_err_to_name(ret)); return ret; }

    ret = mcpwm_operator_connect_timer(ctx->operator, ctx->timer);
    if (ret != ESP_OK) ESP_LOGE(TAG, "Conectar timer: %s", esp_err_to_name(ret));
    return ret;
}

// ─────────────────────────────────────────────────────────────────────────────
//  PASO 3: Comparador
//  Se inicializa en duty 0% para arranque seguro.
// ─────────────────────────────────────────────────────────────────────────────
static esp_err_t init_comparator(buck_pwm_t *ctx) {
    mcpwm_comparator_config_t cmpr_cfg = {
        .flags.update_cmp_on_tez = true,  // Actualiza al inicio del ciclo (sin glitches)
    };
    esp_err_t ret = mcpwm_new_comparator(ctx->operator, &cmpr_cfg, &ctx->comparator);
    if (ret != ESP_OK) { ESP_LOGE(TAG, "Comparador: %s", esp_err_to_name(ret)); return ret; }

    ret = mcpwm_comparator_set_compare_value(ctx->comparator, 0);
    if (ret != ESP_OK) ESP_LOGE(TAG, "Comparador init 0: %s", esp_err_to_name(ret));
    return ret;
}

// ─────────────────────────────────────────────────────────────────────────────
//  PASO 4: Generador — solo Q1 (high-side)
//
//  Lógica PWM estándar para buck asíncrono:
//    • Timer llega a 0 (TEZERO) → HIGH  (Q1 se enciende)
//    • Comparador dispara        → LOW   (Q1 se apaga)
//
//  Sin dead time porque no hay Q2 — el diodo flyback no necesita timing.
// ─────────────────────────────────────────────────────────────────────────────
static esp_err_t init_generator(buck_pwm_t *ctx) {
    mcpwm_generator_config_t gen_cfg = {
        .gen_gpio_num = BUCK_GPIO_HIGH_SIDE,
    };
    esp_err_t ret = mcpwm_new_generator(ctx->operator, &gen_cfg, &ctx->gen_high);
    if (ret != ESP_OK) { ESP_LOGE(TAG, "Generador: %s", esp_err_to_name(ret)); return ret; }

    // Cuando timer = 0 → HIGH (inicio de pulso)
    ret = mcpwm_generator_set_actions_on_timer_event(ctx->gen_high,
        MCPWM_GEN_TIMER_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP,
                                     MCPWM_TIMER_EVENT_EMPTY,
                                     MCPWM_GEN_ACTION_HIGH),
        MCPWM_GEN_TIMER_EVENT_ACTION_END());
    if (ret != ESP_OK) { ESP_LOGE(TAG, "Gen timer action: %s", esp_err_to_name(ret)); return ret; }

    // Cuando contador == duty_ticks → LOW (fin de pulso)
    ret = mcpwm_generator_set_actions_on_compare_event(ctx->gen_high,
        MCPWM_GEN_COMPARE_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP,
                                       ctx->comparator,
                                       MCPWM_GEN_ACTION_LOW),
        MCPWM_GEN_COMPARE_EVENT_ACTION_END());
    if (ret != ESP_OK) ESP_LOGE(TAG, "Gen compare action: %s", esp_err_to_name(ret));
    return ret;
}

// ─────────────────────────────────────────────────────────────────────────────
//  API pública
// ─────────────────────────────────────────────────────────────────────────────

esp_err_t buck_pwm_init(buck_pwm_t *ctx) {
    esp_err_t ret;
    if ((ret = init_timer(ctx))      != ESP_OK) return ret;
    if ((ret = init_operator(ctx))   != ESP_OK) return ret;
    if ((ret = init_comparator(ctx)) != ESP_OK) return ret;
    if ((ret = init_generator(ctx))  != ESP_OK) return ret;

    ESP_LOGI(TAG, "Buck PWM asíncrono inicializado | Freq=%d kHz | Res=%d MHz | GPIO=%d",
             BUCK_FREQ_HZ / 1000,
             BUCK_TIMER_RESOLUTION_HZ / 1000000,
             BUCK_GPIO_HIGH_SIDE);
    return ESP_OK;
}

esp_err_t buck_pwm_start(buck_pwm_t *ctx) {
    esp_err_t ret = mcpwm_timer_enable(ctx->timer);
    if (ret != ESP_OK) { ESP_LOGE(TAG, "Enable timer: %s", esp_err_to_name(ret)); return ret; }

    ret = mcpwm_timer_start_stop(ctx->timer, MCPWM_TIMER_START_NO_STOP);
    if (ret != ESP_OK) ESP_LOGE(TAG, "Start timer: %s", esp_err_to_name(ret));

    ESP_LOGI(TAG, "PWM iniciado");
    return ret;
}

esp_err_t buck_pwm_stop(buck_pwm_t *ctx) {
    esp_err_t ret = mcpwm_timer_start_stop(ctx->timer, MCPWM_TIMER_STOP_EMPTY);
    if (ret != ESP_OK) { ESP_LOGE(TAG, "Stop timer: %s", esp_err_to_name(ret)); return ret; }

    ret = mcpwm_timer_disable(ctx->timer);
    if (ret != ESP_OK) ESP_LOGE(TAG, "Disable timer: %s", esp_err_to_name(ret));

    ESP_LOGI(TAG, "PWM detenido");
    return ret;
}

esp_err_t buck_pwm_set_duty(buck_pwm_t *ctx, float duty_pct) {
    if (duty_pct < 0.0f)   duty_pct = 0.0f;
    if (duty_pct > 100.0f) duty_pct = 100.0f;
    uint32_t ticks = duty_pct_to_ticks(duty_pct);
    esp_err_t ret = mcpwm_comparator_set_compare_value(ctx->comparator, ticks);
    if (ret != ESP_OK) ESP_LOGE(TAG, "Set duty: %s", esp_err_to_name(ret));
    return ret;
}

esp_err_t buck_pwm_set_duty_ticks(buck_pwm_t *ctx, uint32_t ticks) {
    if (ticks > DUTY_MAX) ticks = DUTY_MAX;
    return mcpwm_comparator_set_compare_value(ctx->comparator, ticks);
}
