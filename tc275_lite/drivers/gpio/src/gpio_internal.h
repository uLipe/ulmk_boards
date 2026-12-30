/* SPDX-License-Identifier: MIT */
#ifndef GPIO_INTERNAL_H
#define GPIO_INTERNAL_H

#include <ulmk/microkernel.h>
#include <gpio.h>

#define GPIO_MSG_READY		0u
#define GPIO_MSG_CONFIG		1u
#define GPIO_MSG_SET		2u
#define GPIO_MSG_GET		3u
#define GPIO_MSG_SUBSCRIBE	4u

extern ulmk_ep_t g_gpio_eps[GPIO_MAX];

struct gpio_request {
	uint16_t pin;
	uint32_t arg;
	uint32_t extra;
	uint32_t bit;
};

static inline ulmk_msg_t gpio_pack(uint32_t op, uint16_t pin, uint32_t arg,
				   uint32_t extra, uint32_t bit)
{
	return (ulmk_msg_t){ .label = op, .words = { pin, arg, extra, bit } };
}

static inline int gpio_unpack(const ulmk_msg_t *msg, struct gpio_request *req)
{
	if (msg->words[0] > UINT16_MAX) {
		return ULMK_EINVAL;
	}
	req->pin = msg->words[0];
	req->arg = msg->words[1];
	req->extra = msg->words[2];
	req->bit = msg->words[3];
	return ULMK_OK;
}

static inline ulmk_msg_t gpio_reply(int rc, int level)
{
	return (ulmk_msg_t){ .words = { (uint32_t)rc, (uint32_t)level } };
}

static inline int gpio_status(const ulmk_msg_t *msg, int *level)
{
	int rc = (int32_t)msg->words[0];

	if (level && rc == ULMK_OK) {
		*level = (int)msg->words[1];
	}
	return rc;
}

#endif /* GPIO_INTERNAL_H */
