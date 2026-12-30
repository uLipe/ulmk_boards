/* SPDX-License-Identifier: MIT */
#ifndef UL_PWM_HARDWARE_H
#define UL_PWM_HARDWARE_H

#include <stdbool.h>
#include <stdint.h>

/* Independent 16-bit periods. A fixed clock saturates at the counter limits. */
struct pwm_caps {
	uint32_t clock_hz;
	uint32_t default_hz;
	bool prescaler;
	bool clamp_duty;
};

extern const struct pwm_caps pwm_caps;

int pwm_hw_init(void);
int pwm_hw_configure(uint8_t channel, uint16_t prescaler, uint16_t period);
void pwm_hw_enable(uint8_t channel, bool on, uint16_t active_ticks);
void pwm_hw_duty(uint8_t channel, uint16_t active_ticks);

#endif
