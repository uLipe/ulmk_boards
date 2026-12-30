/* SPDX-License-Identifier: MIT */
#include <adc/_protocol.h>
#include "adc_internal.h"

int adc_config(uint8_t n)
{
	if (n >= ADC_MAX) {
		return ULMK_ESRCH;
	}
	return adc_channel_call(g_adc_ep, ADC_MSG_CONFIG, 0u, NULL);
}

int adc_read(uint8_t n, uint16_t *out)
{
	if (n >= ADC_MAX) {
		return ULMK_ESRCH;
	}
	return adc_channel_call(g_adc_ep, ADC_MSG_READ, 0u, out);
}
