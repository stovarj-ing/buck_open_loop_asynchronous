// main.c — lazo abierto con step por UART

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "buck_pwm.h"
#include "buck_adc.h"

static const char *TAG = "main";

// ─────────────────────────────────────────────
//  AJUSTA ESTOS DOS VALORES
// ─────────────────────────────────────────────
#define DUTY_INICIAL   20.0f   // duty antes del step (%)
#define DUTY_STEP      40.0f   // duty después del step (%)

static SemaphoreHandle_t sem_adc_listo   = NULL;
static volatile bool     step_solicitado = false;
static volatile float    duty_actual     = DUTY_INICIAL;
static buck_pwm_t        buck            = {0};

// ─────────────────────────────────────────────
//  ISR del ADC — sin cambios
// ─────────────────────────────────────────────
static bool IRAM_ATTR adc_conversion_done_cb(adc_continuous_handle_t handle,
                                              const adc_continuous_evt_data_t *edata,
                                              void *user_data)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(sem_adc_listo, &woken);
    return woken == pdTRUE;
}

// ─────────────────────────────────────────────
//  tarea_uart
//  Espera el carácter 's' en la consola serie.
//  Al recibirlo activa el flag — tarea_monitor
//  aplica el step en su próximo ciclo.
// ─────────────────────────────────────────────
static void tarea_uart(void *pvParameters)
{
    uart_config_t cfg = {
        .baud_rate  = 115200,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
    };
    uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0);
    uart_param_config(UART_NUM_0, &cfg);

    uint8_t c;
    while (1) {
        if (uart_read_bytes(UART_NUM_0, &c, 1, portMAX_DELAY) > 0) {
            if (c == 's' || c == 'S') {
                step_solicitado = true;
                ESP_LOGI(TAG, ">>> Step solicitado <<<");
            }
        }
    }
}

// ─────────────────────────────────────────────
//  tarea_monitor
//  Lee Vout cada muestra ADC.
//  Si hay step pendiente → cambia el duty
//  y loguea con marca [STEP] para que sea
//  fácil de encontrar en el monitor serie.
// ─────────────────────────────────────────────
static void tarea_monitor(void *pvParameters)
{
    uint32_t ciclo = 0;
    vTaskDelay(pdMS_TO_TICKS(500));

    while (1) {
        if (xSemaphoreTake(sem_adc_listo, pdMS_TO_TICKS(500)) != pdTRUE) continue;

        float vout = buck_adc_leer_voltaje();
        ciclo++;

        // Aplica el step si fue solicitado
        if (step_solicitado) {
            step_solicitado = false;
            duty_actual = DUTY_STEP;
            buck_pwm_set_duty(&buck, duty_actual);
            ESP_LOGI(TAG, "[STEP] duty → %.1f%%  Vout = %.2f V", duty_actual, vout);
        }

        // Log normal cada 100 muestras (~10 ms a 10 kHz)
        if ((ciclo % 100) == 0) {
            ESP_LOGI(TAG, "[%5lu] Vout = %.2f V  duty = %.1f%%",
                     ciclo, vout, duty_actual);
        }

        taskYIELD();
    }
}

// ─────────────────────────────────────────────
//  app_main — igual que antes + tarea_uart
// ─────────────────────────────────────────────
void app_main(void)
{
    ESP_LOGI(TAG, "Buck asíncrono — lazo abierto con step UART");
    ESP_LOGI(TAG, "Duty inicial: %.1f%%  →  duty step: %.1f%%", DUTY_INICIAL, DUTY_STEP);
    ESP_LOGI(TAG, "Escribe 's' en el monitor serie para aplicar el step");

    sem_adc_listo = xSemaphoreCreateBinary();
    configASSERT(sem_adc_listo != NULL);

    ESP_ERROR_CHECK(buck_pwm_init(&buck));
    ESP_ERROR_CHECK(buck_pwm_set_duty(&buck, DUTY_INICIAL));

    xTaskCreate(tarea_monitor, "monitor", 2048, NULL, 2, NULL);
    xTaskCreate(tarea_uart,    "uart",    2048, NULL, 3, NULL);  // prioridad mayor para no perder chars

    ESP_ERROR_CHECK(buck_adc_init(adc_conversion_done_cb));
    ESP_ERROR_CHECK(buck_adc_start());

    vTaskDelay(pdMS_TO_TICKS(100));
    ESP_ERROR_CHECK(buck_pwm_start(&buck));

    ESP_LOGI(TAG, "PWM activo. Esperando comando de step...");

    while (1) vTaskDelay(pdMS_TO_TICKS(1000));
}