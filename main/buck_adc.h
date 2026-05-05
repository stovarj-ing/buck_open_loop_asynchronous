#pragma once

#include "esp_err.h"
#include "esp_adc/adc_continuous.h"

// ─────────────────────────────────────────────
//  Configuración del ADC
//  Canal 0 → GPIO2 en ESP32-C6
// ─────────────────────────────────────────────
#define BUCK_ADC_CHANNEL     ADC_CHANNEL_0
#define BUCK_ADC_ATTEN       ADC_ATTEN_DB_12
#define BUCK_ADC_SAMPLE_HZ   10000
#define BUCK_ADC_VMAX        3.1f        // Tensión máxima del pin ADC con atten 12 dB
#define BUCK_ADC_RESOLUTION  4095.0f
#define BUCK_ADC_COUNTS_MIN  0
#define BUCK_ADC_COUNTS_MAX  4095
#define BUCK_ADC_DIVISOR     4.27f       // Relación del divisor resistivo (R1+R2)/R2

// ─────────────────────────────────────────────
//  Tipo del callback de conversión (ISR)
// ─────────────────────────────────────────────
typedef bool (*buck_adc_cb_t)(adc_continuous_handle_t handle,
                               const adc_continuous_evt_data_t *edata,
                               void *user_data);

// ─────────────────────────────────────────────
//  API pública
// ─────────────────────────────────────────────
esp_err_t buck_adc_init(buck_adc_cb_t cb);
esp_err_t buck_adc_start(void);
float     buck_adc_leer_voltaje(void);
void      buck_adc_deinit(void);
