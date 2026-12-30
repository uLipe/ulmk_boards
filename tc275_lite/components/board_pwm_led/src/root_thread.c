/* SPDX-License-Identifier: MIT */
/*
 * board_pwm_led — fade LED1/LED2 with GTM TOM PWM (active-low).
 */

#include <stdint.h>
#include <ulmk/microkernel.h>
#include <ulmk/pwm.h>
#include "board_console.h"
#include "board_timer.h"

#define PWM_CH_LED1		0u
#define PWM_CH_LED2		1u
#define PWM_FREQ_HZ		1000u
#define FADE_STEPS		80u
#define FADE_STEP_US		50000u

static void fade_pair(ulmk_dev_t *dev, uint32_t from, uint32_t to)
{
	uint32_t step;
	uint32_t i;
	uint32_t duty1;
	uint32_t duty2;

	for (i = 0u; i <= FADE_STEPS; i++) {
		step = (i * 1000u) / FADE_STEPS;
		if (to >= from) {
			duty1 = from + ((to - from) * step) / 1000u;
		} else {
			duty1 = from - ((from - to) * step) / 1000u;
		}
		duty2 = 1000u - duty1;
		if (ulmk_pwm_set_duty(dev, PWM_CH_LED1, duty1) != ULMK_OK ||
		    ulmk_pwm_set_duty(dev, PWM_CH_LED2, duty2) != ULMK_OK ||
		    board_timer_sleep_us_checked(FADE_STEP_US) != ULMK_OK) {
			board_console_puts("PWM fade failed\r\n");
			ulmk_thread_exit();
		}
	}
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_dev_t dev;
	uint32_t round;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	if (ulmk_device_open("/dev/pwm0", &dev) != ULMK_OK) {
		board_console_puts("open /dev/pwm0 failed\r\n");
		ulmk_thread_exit();
	}

	if (ulmk_pwm_config(&dev, PWM_CH_LED1, PWM_FREQ_HZ, 0u) != ULMK_OK) {
		board_console_puts("pwm_config LED1 failed\r\n");
		ulmk_thread_exit();
	}
	if (ulmk_pwm_config(&dev, PWM_CH_LED2, PWM_FREQ_HZ, 1000u) != ULMK_OK) {
		board_console_puts("pwm_config LED2 failed\r\n");
		ulmk_thread_exit();
	}

	if (ulmk_pwm_enable(&dev, PWM_CH_LED1, true) != ULMK_OK ||
	    ulmk_pwm_enable(&dev, PWM_CH_LED2, true) != ULMK_OK) {
		board_console_puts("PWM enable failed\r\n");
		ulmk_thread_exit();
	}

	board_console_puts("\r\n");
	board_console_puts("ulmk: TC275 Lite PWM LED fade (TOM0 CH12/13)\r\n");
	board_console_puts("LED1/LED2 cross-fade @ 1 kHz PWM, ~4 s ramps\r\n");

	round = 0u;
	for (;;) {
		board_console_printf("fade round %u\r\n", round);
		fade_pair(&dev, 0u, 1000u);
		fade_pair(&dev, 1000u, 0u);
		round++;
	}
}
