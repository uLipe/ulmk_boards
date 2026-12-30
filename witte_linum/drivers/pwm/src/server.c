/* SPDX-License-Identifier: MIT */
#include "../../../../common/pwm/_protocol.h"

ulmk_tid_t pwm_init(uint8_t mod)
{
	return pwm_spawn(mod, 2u, 1536u,
			 ULMK_BOARD_RESOURCE(TIM12) | ULMK_BOARD_RESOURCE(TIM4));
}
