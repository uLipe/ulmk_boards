/* SPDX-License-Identifier: MIT */
#include <ulmk/gpio.h>
#include "gpio_internal.h"

static bool local_device(uint8_t n, ulmk_dev_t *dev)
{
	if (n >= GPIO_MAX || g_gpio_eps[n] == ULMK_EP_INVALID) {
		return false;
	}
	*dev = (ulmk_dev_t){
		.ep = g_gpio_eps[n], .instance = n,
		.class = ULMK_DEV_CLASS_GPIO, .flags = ULMK_DEV_F_PURE,
	};
	return true;
}

int gpio_config(uint8_t n, uint16_t pin, uint32_t dir, uint32_t pull)
{
	ulmk_dev_t dev;

	return local_device(n, &dev) ? ulmk_gpio_config(&dev, pin, dir, pull) : ULMK_ESRCH;
}

int gpio_set(uint8_t n, uint16_t pin, int value)
{
	ulmk_dev_t dev;

	return local_device(n, &dev) ? ulmk_gpio_set(&dev, pin, value) : ULMK_ESRCH;
}

int gpio_get(uint8_t n, uint16_t pin, int *value)
{
	ulmk_dev_t dev;

	return local_device(n, &dev) ? ulmk_gpio_get(&dev, pin, value) : ULMK_ESRCH;
}

int gpio_subscribe(uint8_t n, uint16_t pin, uint32_t edge,
		   ulmk_notif_t notif, uint32_t bit)
{
	ulmk_dev_t dev;

	return local_device(n, &dev) ?
		ulmk_gpio_subscribe(&dev, pin, edge, notif, bit) : ULMK_ESRCH;
}
