/* SPDX-License-Identifier: MIT */
#ifndef PINMUX_INTERNAL_H
#define PINMUX_INTERNAL_H

#include <ulmk/microkernel.h>
#include <pinmux.h>

#define PINMUX_MSG_CONFIG	1u

extern ulmk_ep_t g_pinmux_eps[];

static inline void pinmux_pack(ulmk_msg_t *msg, const pinmux_cfg_t *cfg)
{
	msg->label = PINMUX_MSG_CONFIG;
	msg->words[0] = ((uint32_t)cfg->port << 24) | ((uint32_t)cfg->pin << 16) |
			((uint32_t)cfg->dir << 8) | cfg->pull;
	msg->words[1] = ((uint32_t)cfg->alt << 8) | cfg->flags;
}

static inline int pinmux_unpack(const ulmk_msg_t *msg, pinmux_cfg_t *cfg)
{
	if (msg->label != PINMUX_MSG_CONFIG || msg->words[1] > UINT16_MAX) {
		return ULMK_EINVAL;
	}
	cfg->port = msg->words[0] >> 24;
	cfg->pin = (uint8_t)(msg->words[0] >> 16);
	cfg->dir = (uint8_t)(msg->words[0] >> 8);
	cfg->pull = (uint8_t)msg->words[0];
	cfg->alt = (uint8_t)(msg->words[1] >> 8);
	cfg->flags = (uint8_t)msg->words[1];
	if (cfg->pin > 15u || cfg->dir > PINMUX_DIR_ANALOG ||
	    cfg->pull > PINMUX_PULL_DOWN || cfg->alt > 15u ||
	    (cfg->flags & ~(PINMUX_F_OPENDRAIN | PINMUX_F_VERY_HIGH_SPEED)) ||
	    (cfg->dir == PINMUX_DIR_ANALOG && cfg->alt != PINMUX_ALT_GPIO)) {
		return ULMK_EINVAL;
	}
	return ULMK_OK;
}

#endif /* PINMUX_INTERNAL_H */
