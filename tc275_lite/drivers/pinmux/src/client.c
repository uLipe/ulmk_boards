/* SPDX-License-Identifier: MIT */
#include <ulmk/microkernel.h>
#include "pinmux_internal.h"
#include "board_config.h"

#ifndef ULMK_BOARD_PINMUX_MAX
#define ULMK_BOARD_PINMUX_MAX	1u
#endif

static int pinmux_call(uint8_t n, ulmk_msg_t *msg)
{
	int rc;

	if (n >= ULMK_BOARD_PINMUX_MAX || g_pinmux_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	rc = ulmk_ep_call(g_pinmux_eps[n], msg);
	return rc == ULMK_OK ? (int)(int32_t)msg->words[0] : rc;
}

int pinmux_config(uint8_t n, const pinmux_cfg_t *cfg)
{
	ulmk_msg_t msg;

	if (!cfg) {
		return ULMK_EINVAL;
	}

	msg.label    = PINMUX_MSG_CONFIG;
	msg.words[0] = ((uint32_t)cfg->port << 8) | cfg->pin;
	msg.words[1] = cfg->dir;
	msg.words[2] = cfg->pull;
	msg.words[3] = cfg->alt | ((uint32_t)cfg->flags << 8);
	return pinmux_call(n, &msg);
}

int pinmux_set(uint16_t pin, int value)
{
	ulmk_msg_t msg = { .label = PINMUX_MSG_SET, .words = { pin, !!value } };

	return pinmux_call(0u, &msg);
}

int pinmux_get(uint16_t pin, int *value)
{
	ulmk_msg_t msg = { .label = PINMUX_MSG_GET, .words = { pin } };
	int rc;

	if (!value) {
		return ULMK_EINVAL;
	}
	rc = pinmux_call(0u, &msg);
	if (rc == ULMK_OK) {
		*value = (int)msg.words[1];
	}
	return rc;
}
