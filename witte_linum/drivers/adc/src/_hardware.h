/* SPDX-License-Identifier: MIT */
#ifndef UL_LINUM_ADC_HARDWARE_H
#define UL_LINUM_ADC_HARDWARE_H

#include <adc.h>
#include <adc/_hardware.h>

struct adc_hw {
	void *regs;
};

int adc_prepare(struct adc_hw *hw, ulmk_notif_t ready);

#endif
