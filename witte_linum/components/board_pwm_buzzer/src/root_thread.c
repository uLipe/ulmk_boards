/* SPDX-License-Identifier: MIT */
#include <ulmk/microkernel.h>
#include <ulmk/pwm.h>
#include "board_console.h"
#include "board_timer.h"

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_dev_t dev;
	uint32_t duty = 500u;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	if (ulmk_device_open("/dev/pwm0", &dev) != ULMK_OK ||
	    ulmk_pwm_config(&dev, 1u, 2000u, duty) != ULMK_OK ||
	    ulmk_pwm_enable(&dev, 1u, true) != ULMK_OK) {
		board_console_puts("PWM buzzer init failed\r\n");
		ulmk_thread_exit();
	}
	board_console_puts("PWM buzzer\r\n");
	for (;;) {
		duty = duty ? 0u : 500u;
		if (board_timer_sleep_us_checked(250000u) != ULMK_OK ||
		    ulmk_pwm_set_duty(&dev, 1u, duty) != ULMK_OK) {
			board_console_puts("PWM buzzer update failed\r\n");
			ulmk_thread_exit();
		}
	}
}
