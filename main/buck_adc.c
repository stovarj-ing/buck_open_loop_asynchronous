#include "buck_adc.h"
#include "esp_log.h"

static const char *TAG = "buck_adc";

#define BUCK_ADC_FRAME_SIZE (SOC_ADC_DIGI_DATA_BYTES_PER_CONV * 1)

static adc_continuous_handle_t adc_handle     = NULL;
static uint8_t                 raw_buf[BUCK_ADC_FRAME_SIZE];
static volatile float          ultimo_voltaje = 0.0f;

// ─────────────────────────────────────────────────────────────────────────────
//  buck_adc_init
// ─────────────────────────────────────────────────────────────────────────────
esp_err_t buck_adc_init(buck_adc_cb_t cb)
{
    esp_err_t ret;

    adc_continuous_handle_cfg_t handle_cfg = {
        .max_store_buf_size = BUCK_ADC_FRAME_SIZE * 4,
        .conv_frame_size    = BUCK_ADC_FRAME_SIZE,
    };
    ret = adc_continuous_new_handle(&handle_cfg, &adc_handle);
    if (ret != ESP_OK) { ESP_LOGE(TAG, "Handle: %s", esp_err_to_name(ret)); return ret; }

    adc_digi_pattern_config_t pattern = {
        .atten     = BUCK_ADC_ATTEN,
        .channel   = BUCK_ADC_CHANNEL,
        .unit      = ADC_UNIT_1,
        .bit_width = SOC_ADC_DIGI_MAX_BITWIDTH,
    };

    adc_continuous_config_t adc_cfg = {
        .sample_freq_hz = BUCK_ADC_SAMPLE_HZ,
        .conv_mode      = ADC_CONV_SINGLE_UNIT_1,
        .format         = ADC_DIGI_OUTPUT_FORMAT_TYPE2,
        .pattern_num    = 1,
        .adc_pattern    = &pattern,
    };
    ret = adc_continuous_config(adc_handle, &adc_cfg);
    if (ret != ESP_OK) { ESP_LOGE(TAG, "Config: %s", esp_err_to_name(ret)); return ret; }

    adc_continuous_evt_cbs_t cbs = {
        .on_conv_done = cb,
        .on_pool_ovf  = NULL,
    };
    ret = adc_continuous_register_event_callbacks(adc_handle, &cbs, NULL);
    if (ret != ESP_OK) { ESP_LOGE(TAG, "Callbacks: %s", esp_err_to_name(ret)); return ret; }

    ESP_LOGI(TAG, "ADC inicializado | Canal=%d | Freq=%d Hz", BUCK_ADC_CHANNEL, BUCK_ADC_SAMPLE_HZ);
    return ESP_OK;
}

// ─────────────────────────────────────────────────────────────────────────────
//  buck_adc_start
// ─────────────────────────────────────────────────────────────────────────────
esp_err_t buck_adc_start(void)
{
    esp_err_t ret = adc_continuous_start(adc_handle);
    if (ret != ESP_OK) ESP_LOGE(TAG, "Start: %s", esp_err_to_name(ret));
    return ret;
}

// ─────────────────────────────────────────────────────────────────────────────
//  buck_adc_leer_voltaje
//  Convierte el raw ADC a voltaje real en la salida del buck.
//
//  v_pin  = (raw / 4095) × VMAX          → tensión en el pin ADC
//  vout   = v_pin × DIVISOR              → tensión real en la salida
// ─────────────────────────────────────────────────────────────────────────────
float buck_adc_leer_voltaje(void)
{
    uint32_t leidos = 0;

    esp_err_t ret = adc_continuous_read(adc_handle,
                                         raw_buf,
                                         BUCK_ADC_FRAME_SIZE,
                                         &leidos,
                                         0);

    if (ret != ESP_OK || leidos == 0) {
        return ultimo_voltaje;   // Devuelve el último valor válido
    }

    adc_digi_output_data_t *dato = (adc_digi_output_data_t *)raw_buf;

    if (dato->type2.channel != BUCK_ADC_CHANNEL) {
        return ultimo_voltaje;
    }

    int raw = (int)dato->type2.data;
    if (raw < BUCK_ADC_COUNTS_MIN) raw = BUCK_ADC_COUNTS_MIN;
    if (raw > BUCK_ADC_COUNTS_MAX) raw = BUCK_ADC_COUNTS_MAX;

    float v_pin = ((float)raw / BUCK_ADC_RESOLUTION) * BUCK_ADC_VMAX;
    float vout  = v_pin * BUCK_ADC_DIVISOR;

    ultimo_voltaje = vout;
    return vout;
}

// ─────────────────────────────────────────────────────────────────────────────
//  buck_adc_deinit
// ─────────────────────────────────────────────────────────────────────────────
void buck_adc_deinit(void)
{
    if (adc_handle) {
        adc_continuous_stop(adc_handle);
        adc_continuous_deinit(adc_handle);
        adc_handle = NULL;
    }
    ESP_LOGI(TAG, "ADC liberado");
}
