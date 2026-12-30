/* SPDX-License-Identifier: MIT */
#include <ulmk/microkernel.h>
#include "pinmux_internal.h"
#include "board_config.h"

bool pinmux_started(uint8_t n)
{
	return n < ULMK_BOARD_PINMUX_MAX && g_pinmux_eps[n] != ULMK_EP_INVALID;
}

static int pinmux_call(uint8_t n, ulmk_msg_t *msg, int *value)
{
	int rc;

	if (!pinmux_started(n)) {
		return ULMK_ESRCH;
	}
	rc = ulmk_ep_call(g_pinmux_eps[n], msg);
	return rc == ULMK_OK ? pinmux_result(msg, value) : rc;
}

int pinmux_config(uint8_t n, const pinmux_cfg_t *cfg)
{
	ulmk_msg_t msg;

	if (!cfg) {
		return ULMK_EINVAL;
	}

	msg = pinmux_request(cfg);
	return pinmux_call(n, &msg, NULL);
}

int pinmux_set(uint16_t pin, int value)
{
	ulmk_msg_t msg = pinmux_digital(PINMUX_MSG_SET, pin, value);

	return pinmux_call(0u, &msg, NULL);
}

int pinmux_get(uint16_t pin, int *value)
{
	ulmk_msg_t msg = pinmux_digital(PINMUX_MSG_GET, pin, 0);

	if (!value) {
		return ULMK_EINVAL;
	}
	return pinmux_call(0u, &msg, value);
}
