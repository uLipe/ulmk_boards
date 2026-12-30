/* SPDX-License-Identifier: MIT */
#include <ulmk/microkernel.h>
#include <stdint.h>
#include "gpio_internal.h"

static int gpio_call(uint8_t n, ulmk_msg_t *msg, int *level)
{
	int rc;

	if (n >= GPIO_MAX || g_gpio_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	rc = ulmk_ep_call(g_gpio_eps[n], msg);
	return rc == ULMK_OK ? gpio_status(msg, level) : rc;
}

int gpio_config(uint8_t n, uint16_t pin, uint32_t dir, uint32_t pull)
{
	ulmk_msg_t msg = gpio_pack(GPIO_MSG_CONFIG, pin, dir, pull, 0u);

	return gpio_call(n, &msg, NULL);
}

int gpio_set(uint8_t n, uint16_t pin, int value)
{
	ulmk_msg_t msg = gpio_pack(GPIO_MSG_SET, pin, value, 0u, 0u);

	return gpio_call(n, &msg, NULL);
}

int gpio_get(uint8_t n, uint16_t pin, int *value)
{
	ulmk_msg_t msg = gpio_pack(GPIO_MSG_GET, pin, 0u, 0u, 0u);

	return gpio_call(n, &msg, value);
}

int gpio_subscribe(uint8_t n, uint16_t pin, uint32_t edge,
		   ulmk_notif_t notif, uint32_t bit)
{
	ulmk_msg_t msg = gpio_pack(GPIO_MSG_SUBSCRIBE, pin, edge, notif, bit);

	return gpio_call(n, &msg, NULL);
}
