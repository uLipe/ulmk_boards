/* SPDX-License-Identifier: MIT */
#include <pinmux.h>
#include "gpio_internal.h"
#include "_tc27d.h"

int gpio_hw_config(uint8_t index, uint16_t pin, uint8_t dir, uint8_t pull)
{
	pinmux_cfg_t cfg = {
		.port = pin >> 8, .pin = pin & 0xffu,
		.dir = dir == GPIO_DIR_IN ? PINMUX_DIR_IN : PINMUX_DIR_OUT,
		.pull = pull, .alt = PINMUX_ALT_GPIO,
	};

	return pinmux_config(index, &cfg);
}

int gpio_write_level(uint8_t index, uint16_t pin, int value)
{
	(void)index;
	return pinmux_set(pin, value);
}

int gpio_read_level(uint8_t index, uint16_t pin, int *value)
{
	(void)index;
	return pinmux_get(pin, value);
}

static uint32_t route(uint16_t pin, uint8_t *channel)
{
	const struct eru_pin *rp = eru_lookup(pin);

	if (!rp) {
		return GPIO_EVT_NONE;
	}
	*channel = rp->ch;
	return GPIO_EVT_BOTH;
}

static int arm(uint16_t pin, uint32_t edges)
{
	const struct eru_pin *rp = eru_lookup(pin);

	if (!rp) {
		return ULMK_ENOTSUP;
	}
	eru_arm(rp, edges);
	return ULMK_OK;
}

static int take_events(uint32_t channels, uint32_t *events)
{
	int rc;

	*events = eru_take(channels);
	rc = ulmk_irq_ack(ULMK_BOARD_IRQ_GPIO_ERU);
	/* SRC.CLRR can discard a pulse while masked. Its EIFR bit persists. */
	*events |= eru_take(channels);
	return rc;
}

const struct gpio_irq_ops gpio_eru = {
	.start = start_eru,
	.route = route,
	.arm = arm,
	.take_events = take_events,
};
