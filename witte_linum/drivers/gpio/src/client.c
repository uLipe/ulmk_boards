/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "gpio_internal.h"
#include "../../common/_scalar.h"

static int gpio_call(uint8_t n, ulmk_msg_t *msg, uint32_t *out)
{
	if (n >= GPIO_MAX) {
		return ULMK_ESRCH;
	}
	return scalar_call(g_gpio_eps[n], msg, out);
}

int gpio_config(uint8_t n, uint16_t pin, uint32_t dir, uint32_t pull)
{
	ulmk_msg_t msg = gpio_request(GPIO_MSG_CONFIG, pin, dir, pull, 0u);

	return gpio_call(n, &msg, NULL);
}

int gpio_set(uint8_t n, uint16_t pin, int value)
{
	ulmk_msg_t msg = gpio_request(GPIO_MSG_SET, pin, value, 0u, 0u);

	return gpio_call(n, &msg, NULL);
}

int gpio_get(uint8_t n, uint16_t pin, int *value)
{
	ulmk_msg_t msg = gpio_request(GPIO_MSG_GET, pin, 0u, 0u, 0u);
	uint32_t level;
	int rc;

	rc = gpio_call(n, &msg, &level);
	if (rc == ULMK_OK && value) {
		*value = (int)level;
	}
	return rc;
}

int gpio_subscribe(uint8_t n, uint16_t pin, uint32_t edge,
		   ulmk_notif_t notif, uint32_t bit)
{
	ulmk_msg_t msg = gpio_request(GPIO_MSG_SUBSCRIBE, pin, edge, notif, bit);

	return gpio_call(n, &msg, NULL);
}
