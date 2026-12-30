/* SPDX-License-Identifier: MIT */
#ifndef UL_PINMUX_TC27D_H
#define UL_PINMUX_TC27D_H

#include <pinmux.h>
#include "drivers/common/illd_port.h"

#define PINMUX_RESOURCES ILLD_PORT_MASK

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

static int pad_config(uint64_t *mapped, const pinmux_cfg_t *cfg)
{
	Ifx_P *port = illd_port_map(cfg->port, mapped);

	if (!port) {
		return ULMK_EINVAL;
	}
	illd_port_set_mode(port, cfg->pin, resolve_mode(cfg));
	return ULMK_OK;
}

static int pad_io(uint64_t *mapped, const pinmux_cfg_t *cfg, bool write, int *value)
{
	Ifx_P *port = illd_port_map(cfg->port, mapped);

	if (!port) {
		return ULMK_EINVAL;
	}
	if (!write) {
		*value = IfxPort_getPinState(port, cfg->pin);
	} else if (*value) {
		IfxPort_setPinHigh(port, cfg->pin);
	} else {
		IfxPort_setPinLow(port, cfg->pin);
	}
	return ULMK_OK;
}

#endif
