/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include <touch.h>
#include "board_console.h"
#include "board_services.h"

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	uint16_t x;
	uint16_t y;
	int ret;

	if (board_panel_init(info, BOARD_PANEL_TOUCH) != ULMK_OK) {
		ulmk_thread_exit();
	}

	board_console_puts("\r\ntouch xy\r\nwaiting for touch...\r\n");
	for (;;) {
		ret = touch_wait(0u, 0u);
		if (ret != ULMK_OK) {
			board_console_printf("touch wait err=%d\r\n", ret);
			ulmk_thread_exit();
		}
		ret = touch_read_xy(0u, &x, &y);
		if (ret == ULMK_OK) {
			board_console_printf("touch x=%u y=%u\r\n", x, y);
		} else {
			board_console_printf("touch read err=%d\r\n", ret);
		}
	}
}
