/* SPDX-License-Identifier: MIT */
#include <pwm.h>
#include <pwm/_protocol.h>

_Static_assert(PWM_MAX_CH == PWM_CHANNELS, "check PWM routes");

ulmk_tid_t pwm_init(uint8_t mod)
{
	return pwm_spawn(mod, 2u, 1536u,
			 ULMK_BOARD_RESOURCE(TIM12) | ULMK_BOARD_RESOURCE(TIM4));
}
