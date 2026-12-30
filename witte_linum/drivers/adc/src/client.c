/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <adc/_protocol.h>
#include "adc_internal.h"

int adc_config(uint8_t n)
{
	if (n >= ADC_CH_MAX) {
		return ULMK_EINVAL;
	}
	return adc_channel_call(g_adc_ep, ADC_MSG_CONFIG, n, NULL);
}

int adc_read(uint8_t n, uint16_t *out)
{
	if (!out || n >= ADC_CH_MAX) {
		return ULMK_EINVAL;
	}
	return adc_channel_call(g_adc_ep, ADC_MSG_READ, n, out);
}

int adc_scan_all(uint16_t values[ADC_CH_MAX])
{
	uint8_t n;
	int ret;

	if (!values) {
		return ULMK_EINVAL;
	}
	for (n = 0u; n < ADC_CH_MAX; n++) {
		ret = adc_read(n, &values[n]);
		if (ret != ULMK_OK) {
			return ret;
		}
	}
	return ULMK_OK;
}
