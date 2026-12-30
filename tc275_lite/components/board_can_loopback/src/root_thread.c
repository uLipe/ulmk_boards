/* SPDX-License-Identifier: MIT */
/*
 * board_can_loopback — MultiCAN node 0 internal loopback @ 5 Hz.
 */

#include <stdint.h>
#include <string.h>
#include <ulmk/can.h>
#include <ulmk/microkernel.h>
#include "board_console.h"
#include "board_timer.h"

#define CAN_ID			0x321u
#define PERIOD_US		200000u

static void print_frame(const char *tag, const ulmk_can_frame_t *f)
{
	board_console_printf(
		"%s id=0x%X dlc=%u data=%X %X %X %X %X %X %X %X\r\n",
		tag, f->id, (uint32_t)f->dlc,
		(uint32_t)f->data[0], (uint32_t)f->data[1],
		(uint32_t)f->data[2], (uint32_t)f->data[3],
		(uint32_t)f->data[4], (uint32_t)f->data[5],
		(uint32_t)f->data[6], (uint32_t)f->data[7]);
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_dev_t dev;
	ulmk_can_frame_t tx;
	ulmk_can_frame_t rx;
	uint32_t seq;
	int rc;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	if (ulmk_device_open("/dev/can0", &dev) != ULMK_OK ||
	    ulmk_can_set_filter(&dev, CAN_ID, ULMK_CAN_ID_MASK) != ULMK_OK) {
		board_console_puts("CAN setup failed\r\n");
		ulmk_thread_exit();
	}

	board_console_puts("\r\n");
	board_console_puts(
		"ulmk: TC275 Lite CAN loopback (N0→N1 LBM, P20.8/7)\r\n");
	board_console_puts(
		"500 kbit/s, TLE9251 #NEN low, TX/RX echo @ 5 Hz\r\n");

	seq = 0u;
	tx.id = CAN_ID;
	tx.dlc = 8u;
	for (;;) {
		tx.data[0] = (uint8_t)(seq & 0xFFu);
		tx.data[1] = (uint8_t)((seq >> 8) & 0xFFu);
		tx.data[2] = (uint8_t)((seq >> 16) & 0xFFu);
		tx.data[3] = (uint8_t)((seq >> 24) & 0xFFu);
		tx.data[4] = 0xCAu;
		tx.data[5] = 0xFEu;
		tx.data[6] = 0xBAu;
		tx.data[7] = 0xBEu;

		rc = ulmk_can_send(&dev, &tx);
		if (rc != ULMK_OK) {
			board_console_printf("can_send failed rc=%d\r\n", rc);
		} else {
			print_frame("tx", &tx);
			rc = ulmk_can_recv(&dev, &rx);
			if (rc != ULMK_OK) {
				board_console_printf("can_recv failed %d\r\n", rc);
			} else if (rx.id != tx.id || rx.dlc != tx.dlc ||
				   memcmp(rx.data, tx.data, tx.dlc)) {
				board_console_puts("CAN loopback mismatch\r\n");
			} else {
				print_frame("rx", &rx);
			}
		}
		seq++;
		if (board_timer_sleep_us_checked(PERIOD_US) != ULMK_OK) {
			ulmk_thread_exit();
		}
	}
}
