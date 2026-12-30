/* SPDX-License-Identifier: MIT */
#include <adc/_hardware.h>
#include "adc_internal.h"
#include "_tc27d.h"

#define ADC_TIMEOUT_MS	10u

struct adc_hw {
	ulmk_notif_t notif;
	struct converter adc;
	bool pending;
};

static int finish(struct adc_hw *hw, uint16_t *sample)
{
	uint32_t bits;
	bool valid;
	int rc;

	rc = ulmk_notif_wait_timeout(hw->notif, 1u << ADC_NOTIF_BIT, &bits, ADC_TIMEOUT_MS);
	if (rc != ULMK_OK) {
		return rc;
	}
	valid = conversion_result(&hw->adc, sample);
	hw->pending = !valid;
	rc = ulmk_irq_ack(ADC_SRPN);
	if (rc != ULMK_OK) {
		return rc;
	}
	return valid ? ULMK_OK : ULMK_ETIMEOUT;
}

int adc_hw_drain(struct adc_hw *hw)
{
	uint16_t discard;

	/* A timeout cannot cancel a conversion already in the arbiter. */
	return hw->pending ? finish(hw, &discard) : ULMK_OK;
}

int adc_hw_configure(struct adc_hw *hw, uint8_t channel)
{
	(void)channel;
	return hw->adc.group ? ULMK_OK : converter_init(&hw->adc);
}

int adc_hw_convert(struct adc_hw *hw, uint8_t channel, uint16_t *sample)
{
	int rc;

	(void)channel;
	result_clear(&hw->adc);
	rc = ulmk_irq_ack(ADC_SRPN);
	if (rc != ULMK_OK) {
		return rc;
	}
	hw->pending = true;
	conversion_start(&hw->adc);
	return finish(hw, sample);
}

void adc_hw_entry(void *arg)
{
	static const ulmk_adc_caps_t caps = {
		.channels = 1u, .resolution_bits = 12u,
		.reference_mv = ULMK_BOARD_VADC_VAREF_MV,
	};
	const struct adc_instance *instance = arg;
	struct adc_hw hw = { .notif = instance->notif };

	adc_serve(instance->ep, &hw, &caps);
}
