/* SPDX-License-Identifier: MIT */
#include <pinmux/_hardware.h>
#include "drivers/common/illd_port.h"

/* A PORT mapping belongs to the server that performed it. */
static uint64_t mapped[ULMK_BOARD_PINMUX_MAX] __attribute__((section(".user_bss")));

static IfxPort_Mode resolve_mode(const pinmux_cfg_t *cfg)
{
	const unsigned int step = IfxPort_Mode_outputPushPullAlt1 -
				  IfxPort_Mode_outputPushPullGeneral;
	IfxPort_Mode base;

	if (cfg->dir == PINMUX_DIR_IN) {
		if (cfg->pull == PINMUX_PULL_UP) {
			return IfxPort_Mode_inputPullUp;
		}
		if (cfg->pull == PINMUX_PULL_DOWN) {
			return IfxPort_Mode_inputPullDown;
		}
		return IfxPort_Mode_inputNoPullDevice;
	}
	base = cfg->flags & PINMUX_F_OPENDRAIN ? IfxPort_Mode_outputOpenDrainGeneral :
						  IfxPort_Mode_outputPushPullGeneral;
	return (IfxPort_Mode)(base + step * cfg->alt);
}

static int pad_config(uint8_t n, const pinmux_cfg_t *cfg)
{
	Ifx_P *port;

	if (cfg->dir > PINMUX_DIR_OUT || cfg->alt > 7u ||
	    (cfg->flags & ~PINMUX_F_OPENDRAIN)) {
		return ULMK_EINVAL;
	}
	if (cfg->dir == PINMUX_DIR_IN) {
		if (cfg->alt != PINMUX_ALT_GPIO || cfg->flags) {
			return ULMK_EINVAL;
		}
	} else if (cfg->pull != PINMUX_PULL_NONE) {
		return ULMK_EINVAL;
	}
	port = illd_port_map(cfg->port, &mapped[n]);
	if (!port) {
		return ULMK_EINVAL;
	}
	illd_port_set_mode(port, cfg->pin, resolve_mode(cfg));
	return ULMK_OK;
}

static int pad_io(uint8_t n, uint8_t port_id, uint8_t pin, bool write, int *value)
{
	Ifx_P *port = illd_port_map(port_id, &mapped[n]);

	if (!port) {
		return ULMK_EINVAL;
	}
	if (!write) {
		*value = IfxPort_getPinState(port, pin);
	} else if (*value) {
		IfxPort_setPinHigh(port, pin);
	} else {
		IfxPort_setPinLow(port, pin);
	}
	return ULMK_OK;
}

const struct pinmux_hw pinmux_hw = {
	.resources = ILLD_PORT_MASK,
	.config = pad_config,
	.io = pad_io,
};
