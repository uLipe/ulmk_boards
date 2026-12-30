/* SPDX-License-Identifier: MIT */
#include <gpio.h>
#include <gpio/_hardware.h>
#include <pinmux.h>
#include "../../common/_gpio_port.h"

static struct gpio_ports ports[GPIO_MAX] __attribute__((section(".user_bss")));

int gpio_hw_config(uint8_t index, uint16_t pin, uint8_t dir, uint8_t pull)
{
	pinmux_cfg_t cfg = {
		.port = pin >> 8, .pin = pin & 0xffu,
		.dir = dir == GPIO_DIR_IN ? PINMUX_DIR_IN : PINMUX_DIR_OUT,
		.pull = pull, .alt = PINMUX_ALT_GPIO,
	};

	return pinmux_config(index, &cfg);
}

int gpio_write_level(uint8_t index, uint16_t enc, int value)
{
	GPIO_TypeDef *gpio;
	uint32_t pin;

	if (index >= GPIO_MAX || (enc & 0xffu) > 15u || (enc >> 8) >= GPIO_PORT_COUNT) {
		return ULMK_EINVAL;
	}
	gpio = gpio_port(&ports[index], enc >> 8);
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

int gpio_read_level(uint8_t index, uint16_t enc, int *value)
{
	GPIO_TypeDef *gpio;
	uint32_t pin;

	if (!value || index >= GPIO_MAX || (enc & 0xffu) > 15u ||
	    (enc >> 8) >= GPIO_PORT_COUNT) {
		return ULMK_EINVAL;
	}
	gpio = gpio_port(&ports[index], enc >> 8);
	if (!gpio) {
		return ULMK_ENOMEM;
	}
	pin = 1u << (enc & 0xffu);
	*value = LL_GPIO_IsInputPinSet(gpio, pin) ? 1 : 0;
	return ULMK_OK;
}
