/* SPDX-License-Identifier: MIT */
#include <ulmk/microkernel.h>
#include <ulmk/pwm.h>
#include "board_console.h"
#include "board_timer.h"

static void step(ulmk_dev_t *dev, uint32_t duty)
{
	if (ulmk_pwm_set_duty(dev, 0u, duty) != ULMK_OK ||
	    board_timer_sleep_us_checked(20000u) != ULMK_OK) {
		board_console_puts("PWM backlight update failed\r\n");
		ulmk_thread_exit();
	}
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_dev_t dev;
	uint32_t duty;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	if (ulmk_device_open("/dev/pwm0", &dev) != ULMK_OK ||
	    ulmk_pwm_config(&dev, 0u, 1000u, 0u) != ULMK_OK ||
	    ulmk_pwm_enable(&dev, 0u, true) != ULMK_OK) {
		board_console_puts("PWM backlight init failed\r\n");
		ulmk_thread_exit();
	}
	board_console_puts("PWM backlight\r\n");
	for (;;) {
		for (duty = 0u; duty <= 1000u; duty += 50u) {
			step(&dev, duty);
		}
		for (duty = 1000u; duty > 0u; duty -= 50u) {
			step(&dev, duty);
		}
	}
}
