/* SPDX-License-Identifier: MIT */
#ifndef ADC_H
#define ADC_H

#include <ulmk/microkernel.h>
#include <stdint.h>
#include "board_config.h"

#define ADC_MAX	ULMK_BOARD_ADC_MAX

/*
 * Root calls adc_init(0) and waits for the server to map VADC and configure
 * AN0 (G0, channel 0, result 0, G0SR0). adc_config(0) is idempotent.
 */
ulmk_tid_t adc_init(uint8_t n);
int adc_config(uint8_t n);

/* Requires the scheduler tick. Wait up to 10 ms per result, including a
 * separate drain of any previous timed-out conversion. On error *out is
 * unchanged. Zero is a valid 12-bit sample. */
int adc_read(uint8_t n, uint16_t *out);

#endif /* ADC_H */
