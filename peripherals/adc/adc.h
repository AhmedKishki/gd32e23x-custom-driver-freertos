#pragma once
#include "product.h"
#include "gpio.h"

int adc_init(void);
int adc_read_channel_mV(uint8_t channel);
int adc_read_channel_raw(uint8_t channel);