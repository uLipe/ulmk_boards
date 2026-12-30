/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include <ulmk/can.h>
#include <ulmk/microkernel.h>
#include "board_console.h"
#include "board_timer.h"

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_dev_t sender;
	ulmk_dev_t receiver;
	ulmk_can_frame_t tx = { .id = 0x123u, .dlc = 4u };
	ulmk_can_frame_t rx;
	uint32_t seq;
	int rc;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	if (ulmk_device_open("/dev/can0", &sender) != ULMK_OK ||
	    ulmk_device_open("/dev/can1", &receiver) != ULMK_OK ||
	    ulmk_can_set_filter(&receiver, tx.id, ULMK_CAN_ID_MASK) != ULMK_OK) {
		board_console_puts("CAN loopback init failed\r\n");
		ulmk_thread_exit();
	}
	for (seq = 0u;; seq++) {
		tx.data[0] = (uint8_t)seq;
		tx.data[1] = (uint8_t)(seq >> 8);
		tx.data[2] = 0xCAu;
		tx.data[3] = 0x4Eu;
		rc = ulmk_can_send(&sender, &tx);
		if (rc != ULMK_OK) {
			board_console_printf("can_send failed rc=%d\r\n", rc);
		} else {
			board_console_printf("tx id=%x\r\n", tx.id);
			rc = ulmk_can_recv(&receiver, &rx);
			if (rc != ULMK_OK) {
				board_console_printf("can_recv failed rc=%d\r\n", rc);
			} else if (rx.id != tx.id || rx.dlc != tx.dlc ||
				   memcmp(rx.data, tx.data, tx.dlc)) {
				board_console_puts("CAN loopback mismatch\r\n");
			} else {
				board_console_printf("rx id=%x\r\n", rx.id);
			}
		}
		if (board_timer_sleep_us_checked(100000u) != ULMK_OK) {
			ulmk_thread_exit();
		}
	}
}
