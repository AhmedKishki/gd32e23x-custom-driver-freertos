#include "adc.h"
#include "rc.h"

#include "FreeRTOS.h"
#include "gd32e23x_adc.h"
#include "gd32e23x_rcu.h"
#include "task.h"
#include "semphr.h"


/* This target has one fixed ADC and clock configuration. */
#define ADC_CLOCK                       RCU_ADC
#define ADC_CLOCK_CONFIG                RCU_ADCCK_APB2_DIV2

/* The driver converts one software-triggered regular channel at a time. */
#define ADC_DRIVER_RESOLUTION           ADC_RESOLUTION_12B
#define ADC_DRIVER_ALIGNMENT            ADC_DATAALIGN_RIGHT
#define ADC_DRIVER_SCAN_MODE            ADC_SCAN_MODE
#define ADC_DRIVER_CONTINUOUS_MODE      ADC_CONTINUOUS_MODE
#define ADC_DRIVER_TRIGGER_CHANNEL      ADC_REGULAR_CHANNEL
#define ADC_DRIVER_TRIGGER_SOURCE       ADC_EXTTRIG_REGULAR_NONE
#define ADC_DRIVER_TRIGGER_ENABLE       ENABLE
#define ADC_DRIVER_CHANNEL_COUNT        1U
#define ADC_DRIVER_REGULAR_RANK         0U
#define ADC_STABILIZATION_ITERATIONS    1000U
#define ADC_MV_SAMPLE_TIME              ADC_SAMPLETIME_7POINT5
#define ADC_RAW_SAMPLE_TIME             ADC_SAMPLETIME_1POINT5
#define ADC_EOC_TIMEOUT_MS              2U
/* One tick more, so the timeout is never 0 ticks or cut short by a partial tick. */
#define ADC_EOC_TIMEOUT_TICKS           (pdMS_TO_TICKS(ADC_EOC_TIMEOUT_MS) + 1U)
/* Full-scale reference in millivolts (VDDA). */
#define ADC_TO_MV_SCALE                 3300U


static StaticSemaphore_t adc_mutex_buf;
static SemaphoreHandle_t adc_mutex;
int adc_init(void) {
    adc_deinit();
    rcu_periph_clock_enable(ADC_CLOCK);
    rcu_adc_clock_config(ADC_CLOCK_CONFIG);
    adc_resolution_config(ADC_DRIVER_RESOLUTION);
    adc_data_alignment_config(ADC_DRIVER_ALIGNMENT);
    adc_special_function_config(ADC_DRIVER_SCAN_MODE, DISABLE);
    adc_special_function_config(ADC_DRIVER_CONTINUOUS_MODE, DISABLE);
    adc_external_trigger_source_config(ADC_DRIVER_TRIGGER_CHANNEL,
                                       ADC_DRIVER_TRIGGER_SOURCE);
    adc_external_trigger_config(ADC_DRIVER_TRIGGER_CHANNEL,
                                ADC_DRIVER_TRIGGER_ENABLE);
    adc_channel_length_config(ADC_DRIVER_TRIGGER_CHANNEL,
                              ADC_DRIVER_CHANNEL_COUNT);

    adc_enable();
    for (volatile uint32_t i = 0U;
         i < ADC_STABILIZATION_ITERATIONS; i++) {
    }
    adc_calibration_enable();

    adc_mutex = xSemaphoreCreateMutexStatic(&adc_mutex_buf);
    return OK;
}

int adc_read_channel_mV(uint8_t channel, uint32_t *output_mv) {
    TickType_t start_tick;

    if (output_mv == NULL) {
        return BADPARAM;
    }
    if (adc_mutex == NULL) {
        return NOTREADY;
    }

    if (xSemaphoreTake(adc_mutex, portMAX_DELAY) != pdTRUE) {
        return BUSY;
    }

    /* Configure regular channel rank 0. */
    adc_regular_channel_config(ADC_DRIVER_REGULAR_RANK, channel,
                               ADC_MV_SAMPLE_TIME);
    adc_software_trigger_enable(ADC_DRIVER_TRIGGER_CHANNEL);
    start_tick = xTaskGetTickCount();

    while (!adc_flag_get(ADC_FLAG_EOC)) {
        if ((TickType_t)(xTaskGetTickCount() - start_tick) >=
            ADC_EOC_TIMEOUT_TICKS) {
            adc_flag_clear(ADC_FLAG_EOC);
            xSemaphoreGive(adc_mutex);
            return ADC_ERR_EOC;
        }
    }

    /* Read conversion result. */
    const uint16_t raw12 = adc_regular_data_read();
    adc_flag_clear(ADC_FLAG_EOC);

    /* Scale to the full-scale reference voltage, rounded. */
    *output_mv = ((uint32_t)raw12 * ADC_TO_MV_SCALE + 2047U) / 4095U;
    xSemaphoreGive(adc_mutex);
    return OK;
}

int adc_read_channel_raw(uint8_t channel, uint32_t *output) { 
    TickType_t start_tick;

    if (output == NULL) {
        return BADPARAM;
    }
    if (adc_mutex == NULL) {
        return NOTREADY;
    }
    if (xSemaphoreTake(adc_mutex, portMAX_DELAY) != pdTRUE) {
        return BUSY;
    }

    adc_regular_channel_config(ADC_DRIVER_REGULAR_RANK, channel,
                               ADC_RAW_SAMPLE_TIME);
    adc_software_trigger_enable(ADC_DRIVER_TRIGGER_CHANNEL);
    start_tick = xTaskGetTickCount();

    while (!adc_flag_get(ADC_FLAG_EOC)) {
        if ((TickType_t)(xTaskGetTickCount() - start_tick) >=
            ADC_EOC_TIMEOUT_TICKS) {
            adc_flag_clear(ADC_FLAG_EOC);
            xSemaphoreGive(adc_mutex);
            return ADC_ERR_EOC;
        }
    }

    adc_flag_clear(ADC_FLAG_EOC);
    *output = (uint32_t)adc_regular_data_read();
    xSemaphoreGive(adc_mutex);
    return OK;
}
