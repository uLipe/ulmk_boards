/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "adc_internal.h"
#include "../../common/_scalar.h"

int adc_config(uint8_t n)
{
	ulmk_msg_t msg = scalar_request(ADC_MSG_CONFIG, n);

	if (n >= ADC_CH_MAX) {
		return ULMK_EINVAL;
	}
	return scalar_call(g_adc_ep, &msg, NULL);
}

int adc_read(uint8_t n, uint16_t *out)
{
	ulmk_msg_t msg = scalar_request(ADC_MSG_READ, n);
	uint32_t sample;
	int ret;

	if (!out || n >= ADC_CH_MAX) {
		return ULMK_EINVAL;
	}
	ret = scalar_call(g_adc_ep, &msg, &sample);
	if (ret == ULMK_OK) {
		*out = (uint16_t)sample;
	}
	return ret;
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
