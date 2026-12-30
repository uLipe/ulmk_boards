/* SPDX-License-Identifier: MIT */
#include <pinmux/_hardware.h>
#include "../../common/_gpio_port.h"

static struct gpio_ports ports[ULMK_BOARD_PINMUX_MAX] __attribute__((section(".user_bss")));

static int pad_config(uint8_t n, const pinmux_cfg_t *cfg)
{
	GPIO_TypeDef *gpio;
	uint32_t pin;
	uint32_t pull;
	uint32_t ot;
	uint32_t speed;

	if (cfg->port >= GPIO_PORT_COUNT || cfg->dir > PINMUX_DIR_ANALOG ||
	    cfg->alt > 15u ||
	    (cfg->flags & ~(PINMUX_F_OPENDRAIN | PINMUX_F_VERY_HIGH_SPEED)) ||
	    (cfg->dir == PINMUX_DIR_ANALOG && cfg->alt != PINMUX_ALT_GPIO)) {
		return ULMK_EINVAL;
	}
	gpio = gpio_port(&ports[n], cfg->port);
	if (!gpio) {
		return ULMK_ENOMEM;
	}

	pin = 1u << cfg->pin;
	if (cfg->dir == PINMUX_DIR_ANALOG) {
		LL_GPIO_SetPinMode(gpio, pin, LL_GPIO_MODE_ANALOG);
		LL_GPIO_SetPinPull(gpio, pin, LL_GPIO_PULL_NO);
		return ULMK_OK;
	}
	pull = LL_GPIO_PULL_NO;
	if (cfg->pull == PINMUX_PULL_UP) {
		pull = LL_GPIO_PULL_UP;
	} else if (cfg->pull == PINMUX_PULL_DOWN) {
		pull = LL_GPIO_PULL_DOWN;
	}
	speed = (cfg->flags & PINMUX_F_VERY_HIGH_SPEED) ?
		LL_GPIO_SPEED_FREQ_VERY_HIGH : LL_GPIO_SPEED_FREQ_HIGH;
	ot = (cfg->flags & PINMUX_F_OPENDRAIN) ?
		LL_GPIO_OUTPUT_OPENDRAIN : LL_GPIO_OUTPUT_PUSHPULL;

	if (cfg->alt != PINMUX_ALT_GPIO) {
		LL_GPIO_SetPinMode(gpio, pin, LL_GPIO_MODE_ALTERNATE);
		LL_GPIO_SetPinSpeed(gpio, pin, speed);
		LL_GPIO_SetPinPull(gpio, pin, pull);
		LL_GPIO_SetPinOutputType(gpio, pin, ot);
		if (cfg->pin < 8u) {
			LL_GPIO_SetAFPin_0_7(gpio, pin, cfg->alt);
		} else {
			LL_GPIO_SetAFPin_8_15(gpio, pin, cfg->alt);
		}
		return ULMK_OK;
	}

	if (cfg->dir == PINMUX_DIR_IN) {
		LL_GPIO_SetPinMode(gpio, pin, LL_GPIO_MODE_INPUT);
		LL_GPIO_SetPinPull(gpio, pin, pull);
	} else {
		LL_GPIO_SetPinMode(gpio, pin, LL_GPIO_MODE_OUTPUT);
		LL_GPIO_SetPinOutputType(gpio, pin, ot);
		LL_GPIO_SetPinSpeed(gpio, pin, speed);
		LL_GPIO_SetPinPull(gpio, pin, pull);
	}
	return ULMK_OK;
}

const struct pinmux_hw pinmux_hw = {
	.resources = ULMK_BOARD_RESOURCE(GPIO),
	.config = pad_config,
};
