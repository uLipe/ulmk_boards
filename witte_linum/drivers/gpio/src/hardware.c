/* SPDX-License-Identifier: MIT */
#include "../../common/_gpio_port.h"
#include "_hardware.h"

static struct gpio_ports ports __attribute__((section(".user_bss")));

int gpio_write_level(uint16_t enc, int value)
{
	GPIO_TypeDef *gpio;
	uint32_t pin;

	if ((enc & 0xffu) > 15u || (enc >> 8) >= GPIO_PORT_COUNT) {
		return ULMK_EINVAL;
	}
	gpio = gpio_port(&ports, enc >> 8);
	if (!gpio) {
		return ULMK_ENOMEM;
	}
	pin = 1u << (enc & 0xffu);
	if (value) {
		LL_GPIO_SetOutputPin(gpio, pin);
	} else {
		LL_GPIO_ResetOutputPin(gpio, pin);
	}
	return ULMK_OK;
}

int gpio_read_level(uint16_t enc, int *value)
{
	GPIO_TypeDef *gpio;
	uint32_t pin;

	if (!value || (enc & 0xffu) > 15u || (enc >> 8) >= GPIO_PORT_COUNT) {
		return ULMK_EINVAL;
	}
	gpio = gpio_port(&ports, enc >> 8);
	if (!gpio) {
		return ULMK_ENOMEM;
	}
	pin = 1u << (enc & 0xffu);
	*value = LL_GPIO_IsInputPinSet(gpio, pin) ? 1 : 0;
	return ULMK_OK;
}
