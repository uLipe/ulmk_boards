/* SPDX-License-Identifier: MIT */
#include <ulmk/microkernel.h>
#include "adc_internal.h"

static int request(uint8_t n, uint32_t op, uint16_t *out)
{
	ulmk_msg_t msg = adc_request(op);
	int rc;

	if (n >= ADC_MAX || g_adc_ep == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	rc = ulmk_ep_call(g_adc_ep, &msg);
	return rc == ULMK_OK ? adc_result(&msg, out) : rc;
}

int adc_config(uint8_t n)
{
	return request(n, ADC_MSG_CONFIG, NULL);
}

int adc_read(uint8_t n, uint16_t *out)
{
	return request(n, ADC_MSG_READ, out);
}
