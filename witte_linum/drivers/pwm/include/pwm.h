/* SPDX-License-Identifier: MIT */
#ifndef PWM_H
#define PWM_H

#include <stdint.h>
#include <ulmk/microkernel.h>
#include "board_config.h"

#define PWM_MAX_CH	ULMK_BOARD_PWM_MAX

/*
 * Independent active-high channels. Configure leaves the output disabled.
 * Frequency 1..120000000 Hz, duty 0..1000 permille. The smallest prescaler
 * fitting a 16-bit period is used; period and active ticks round down.
 */
ulmk_tid_t pwm_init(uint8_t mod);
int pwm_config(uint8_t n, uint32_t freq_hz, uint32_t duty_permille);
int pwm_set_duty(uint8_t n, uint32_t duty_permille);
int pwm_enable(uint8_t n, int on);

#endif /* PWM_H */
