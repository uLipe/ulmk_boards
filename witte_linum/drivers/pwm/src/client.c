/* SPDX-License-Identifier: MIT */
#include <pwm.h>
#include <pwm/_protocol.h>

int pwm_config(uint8_t n, uint32_t freq_hz, uint32_t duty_permille)
{
	if (n >= PWM_MAX_CH || freq_hz == 0u || duty_permille > 1000u) {
		return ULMK_EINVAL;
	}
	return pwm_call(g_pwm_ep, PWM_MSG_CONFIG, n, freq_hz, duty_permille);
}

int pwm_set_duty(uint8_t n, uint32_t duty_permille)
{
	if (n >= PWM_MAX_CH || duty_permille > 1000u) {
		return ULMK_EINVAL;
	}
	return pwm_call(g_pwm_ep, PWM_MSG_DUTY, n, duty_permille, 0u);
}

int pwm_enable(uint8_t n, int on)
{
	if (n >= PWM_MAX_CH) {
		return ULMK_EINVAL;
	}
	return pwm_call(g_pwm_ep, PWM_MSG_ENABLE, n, on != 0, 0u);
}
