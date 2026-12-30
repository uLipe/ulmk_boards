/* SPDX-License-Identifier: MIT */
#include "../../../../common/pwm/_protocol.h"

ulmk_tid_t pwm_init(uint8_t mod)
{
	return pwm_spawn(mod, 3u, 2048u, ULMK_BOARD_RESOURCE(GTM));
}
