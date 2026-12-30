/* SPDX-License-Identifier: MIT */
#ifndef UL_ADC_HARDWARE_H
#define UL_ADC_HARDWARE_H

#include <adc.h>

int adc_prepare(ulmk_notif_t ready);
int adc_configure_pad(uint8_t n);
int adc_one_shot(uint8_t n, uint16_t *out);

#endif
