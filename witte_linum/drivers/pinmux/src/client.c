/* SPDX-License-Identifier: MIT */
#include <ulmk/microkernel.h>
#include <stdint.h>
#include "board_config.h"
#include "pinmux_internal.h"
#include "../../common/_scalar.h"

int pinmux_config(uint8_t n, const pinmux_cfg_t *cfg)
{
	ulmk_msg_t msg = {0};

	if (!cfg) {
		return ULMK_EINVAL;
	}
	if (n >= ULMK_BOARD_PINMUX_MAX) {
		return ULMK_ESRCH;
	}
	pinmux_pack(&msg, cfg);
	return scalar_call(g_pinmux_eps[n], &msg, NULL);
}
