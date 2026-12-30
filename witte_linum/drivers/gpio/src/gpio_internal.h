/* SPDX-License-Identifier: MIT */
#ifndef GPIO_INTERNAL_H
#define GPIO_INTERNAL_H

#include <ulmk/microkernel.h>
#include <gpio.h>

#define GPIO_MSG_CONFIG		1u
#define GPIO_MSG_SET		2u
#define GPIO_MSG_GET		3u
#define GPIO_MSG_SUBSCRIBE	4u

extern ulmk_ep_t g_gpio_eps[GPIO_MAX];

static inline ulmk_msg_t gpio_request(uint32_t op, uint16_t pin, uint32_t arg,
				      uint32_t extra, uint32_t bit)
{
	return (ulmk_msg_t){ .label = op, .words = { pin, arg, extra, bit } };
}

static inline int gpio_unpack(const ulmk_msg_t *msg, uint16_t *pin,
			      uint32_t *arg, uint32_t *extra)
{
	if (msg->words[0] > UINT16_MAX) {
		return ULMK_EINVAL;
	}
	*pin = msg->words[0];
	*arg = msg->words[1];
	*extra = msg->words[2];
	return ULMK_OK;
}

#endif /* GPIO_INTERNAL_H */
