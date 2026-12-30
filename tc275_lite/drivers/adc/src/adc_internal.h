/* SPDX-License-Identifier: MIT */
#ifndef ADC_INTERNAL_H
#define ADC_INTERNAL_H

#include <adc.h>

#define ADC_NOTIF_BIT	0u
#define ADC_SRPN	ULMK_BOARD_IRQ_VADC_G0

struct adc_instance {
	ulmk_ep_t ep;
	ulmk_notif_t notif;
};

extern ulmk_ep_t g_adc_ep;
void adc_hw_entry(void *arg);

#endif /* ADC_INTERNAL_H */
