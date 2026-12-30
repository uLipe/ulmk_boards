/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/adc.h>
#include "board_console.h"
#include "board_timer.h"

#define SCAN_CHANNELS	10u

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_dev_t dev;
	ulmk_adc_caps_t caps;
	uint16_t values[SCAN_CHANNELS];
	uint8_t channel;
	int rc;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	if (ulmk_device_open("/dev/adc0", &dev) != ULMK_OK ||
	    ulmk_adc_get_caps(&dev, &caps) != ULMK_OK || caps.channels < SCAN_CHANNELS) {
		board_console_puts("ADC scan init failed\r\n");
		ulmk_thread_exit();
	}
	board_console_puts("ADC scan\r\n");
	for (;;) {
		for (channel = 0u; channel < SCAN_CHANNELS; channel++) {
			rc = ulmk_adc_read(&dev, channel, &values[channel]);
			if (rc != ULMK_OK) {
				break;
			}
		}
		if (channel == SCAN_CHANNELS) {
			board_console_printf(
				"ch0=%u ch1=%u ch2=%u ch3=%u ch4=%u\r\n",
				values[0], values[1], values[2], values[3],
				values[4]);
			board_console_printf(
				"ch5=%u ch6=%u ch7=%u ch8=%u ch9=%u\r\n",
				values[5], values[6], values[7], values[8],
				values[9]);
		} else {
			board_console_printf("ADC scan fail ch%u: %d\r\n", channel, rc);
		}
		if (board_timer_sleep_us_checked(500000u) != ULMK_OK) {
			ulmk_thread_exit();
		}
	}
}
