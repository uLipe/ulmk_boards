/* SPDX-License-Identifier: MIT */
#include <pwm.h>
#include <pwm/_protocol.h>

int pwm_config(uint8_t n, uint32_t freq_hz, uint32_t duty_permille)
{
	if (n >= PWM_MAX_CH) {
		return ULMK_ESRCH;
	}
	if (freq_hz > 0x00FFFFFFu) {
		freq_hz = 0x00FFFFFFu;
	}
	return pwm_call(g_pwm_ep, PWM_MSG_CONFIG, n, freq_hz, duty_permille);
}

int pwm_set_duty(uint8_t n, uint32_t duty_permille)
{
	if (n >= PWM_MAX_CH) {
		return ULMK_ESRCH;
	}
	return pwm_call(g_pwm_ep, PWM_MSG_DUTY, n, duty_permille, 0u);
}

int pwm_enable(uint8_t n, int on)
{
	if (n >= PWM_MAX_CH) {
		return ULMK_ESRCH;
	}
	return pwm_call(g_pwm_ep, PWM_MSG_ENABLE, n, (uint32_t)on, 0u);
}
