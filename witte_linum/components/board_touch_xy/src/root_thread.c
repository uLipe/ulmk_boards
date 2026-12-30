/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include <ulmk/input.h>
#include "board_console.h"

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_input_t input = {0};
	ulmk_input_event_t event;
	uint16_t x = 0u;
	uint16_t y = 0u;
	int pressed = 0;
	int ret;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	ret = ulmk_device_open("/dev/input0", &input.dev);
	if (ret != ULMK_OK) {
		board_console_printf("touch open err=%d\r\n", ret);
		ulmk_thread_exit();
	}

	board_console_puts("\r\ntouch xy\r\nwaiting for touch...\r\n");
	for (;;) {
		ret = ulmk_input_wait(&input, &event, 0u);
		if (ret == ULMK_ESRCH) {
			board_console_printf("touch read err=%d\r\n", ret);
			continue;
		}
		if (ret != 1) {
			board_console_printf("touch wait err=%d\r\n", ret);
			ulmk_thread_exit();
		}
		if (event.type == ULMK_INPUT_ABS && event.code == ULMK_INPUT_ABS_X) {
			x = event.value;
		} else if (event.type == ULMK_INPUT_ABS && event.code == ULMK_INPUT_ABS_Y) {
			y = event.value;
		} else if (event.type == ULMK_INPUT_KEY && event.code == ULMK_INPUT_KEY_TOUCH) {
			pressed = event.value;
		} else if (event.type == ULMK_INPUT_SYNC && pressed) {
			board_console_printf("touch x=%u y=%u\r\n", x, y);
		}
	}
}
