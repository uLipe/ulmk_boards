/* SPDX-License-Identifier: MIT */
#ifndef ADC_INTERNAL_H
#define ADC_INTERNAL_H

#include <ulmk/microkernel.h>
#include <adc.h>

#define ADC_MSG_CONFIG	1u
#define ADC_MSG_READ	2u

extern ulmk_ep_t g_adc_ep;

static inline ulmk_msg_t adc_request(uint32_t op)
{
	return (ulmk_msg_t){
		.label = op,
		.words = { ULMK_BOARD_ADC0_GROUP, ULMK_BOARD_ADC0_CHANNEL }
	};
}

static inline bool adc_valid(const ulmk_msg_t *msg)
{
	return (msg->label == ADC_MSG_CONFIG || msg->label == ADC_MSG_READ) &&
	       msg->words[0] == ULMK_BOARD_ADC0_GROUP &&
	       msg->words[1] == ULMK_BOARD_ADC0_CHANNEL;
}

static inline ulmk_msg_t adc_reply(int status, uint16_t sample)
{
	return (ulmk_msg_t){ .words = { (uint32_t)status, sample } };
}

static inline int adc_result(const ulmk_msg_t *msg, uint16_t *out)
{
	int rc = (int32_t)msg->words[0];

	if (rc == ULMK_OK && out) {
		*out = (uint16_t)msg->words[1];
	}
	return rc;
}

#endif /* ADC_INTERNAL_H */
