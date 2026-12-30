/* SPDX-License-Identifier: MIT */
/*
 * board_adc_pot — read the Lite Kit potentiometer (AN0) and print voltage.
 */

#include <stdint.h>
#include <ulmk/adc.h>
#include "board_console.h"
#include "board_timer.h"

#define ADC_CH		0u
#define SAMPLE_US	200000u

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_dev_t dev;
	ulmk_adc_caps_t caps;
	uint16_t raw;
	uint32_t full_scale;
	uint32_t mv;
	uint32_t frac;
	int rc;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	if (ulmk_device_open("/dev/adc0", &dev) != ULMK_OK ||
	    ulmk_adc_get_caps(&dev, &caps) != ULMK_OK || !caps.reference_mv ||
	    ulmk_adc_config(&dev, ADC_CH) != ULMK_OK) {
		board_console_puts("ADC pot setup failed\r\n");
		ulmk_thread_exit();
	}
	full_scale = (1u << caps.resolution_bits) - 1u;

	board_console_puts("\r\n");
	board_console_puts("ulmk: TC275 Lite ADC pot (AN0 / G0CH0)\r\n");
	board_console_puts("Turn the potentiometer — samples @ 5 Hz\r\n");

	for (;;) {
		rc = ulmk_adc_read(&dev, ADC_CH, &raw);
		if (rc == ULMK_OK) {
			mv = ((uint32_t)raw * caps.reference_mv) / full_scale;
			frac = mv % 1000u;
			board_console_printf(
				"pot raw=%u  V=%u.%u%u%u V\r\n",
				(uint32_t)raw, mv / 1000u,
				frac / 100u, (frac / 10u) % 10u, frac % 10u);
		} else {
			board_console_printf("ADC read failed: %d\r\n", rc);
		}
		if (board_timer_sleep_us_checked(SAMPLE_US) != ULMK_OK) {
			ulmk_thread_exit();
		}
	}
}
