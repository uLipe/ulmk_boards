/* doc:start client */
/* SPDX-License-Identifier: MIT */
#include <stdbool.h>
#include <stdint.h>
#include <ulmk/can.h>
#include <ulmk/microkernel.h>
#include "board_console.h"
#include "board_timer.h"

#define FRAME_ID	0x321u

/* doc:start exchange */
static bool exchange(const ulmk_dev_t *sender, const ulmk_dev_t *receiver,
		     uint8_t seq)
{
	ulmk_can_frame_t tx = { .id = FRAME_ID, .dlc = 1u, .data = { seq } };
	ulmk_can_frame_t rx;
	int rc;

	rc = ulmk_can_send(sender, &tx);
	if (rc != ULMK_OK) {
		board_console_printf("send rc=%d\r\n", rc);
		return false;
	}
	board_console_printf("tx seq=%u\r\n", (uint32_t)seq);
	rc = ulmk_can_recv(receiver, &rx);
	if (rc != ULMK_OK) {
		board_console_printf("recv rc=%d\r\n", rc);
		return false;
	}
	if (rx.id != tx.id || rx.dlc != tx.dlc || rx.data[0] != seq) {
		board_console_puts("CAN mismatch\r\n");
		return false;
	}
	board_console_printf("matched seq=%u\r\n", (uint32_t)rx.data[0]);
	return true;
}
/* doc:end exchange */
/* doc:end client */

/* doc:start root */
static void close_device(ulmk_dev_t *dev)
{
	int rc;

	rc = ulmk_device_close(dev);
	if (rc != ULMK_OK) {
		board_console_printf("close rc=%d\r\n", rc);
	}
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_dev_t sender;
	ulmk_dev_t receiver;
	uint8_t seq = 0u;
	int rc;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	board_console_puts("my_can: /dev/can0 -> " RX_PATH "\r\n");
	rc = ulmk_device_open("/dev/can0", &sender);
	if (rc != ULMK_OK) {
		board_console_printf("open TX rc=%d\r\n", rc);
		ulmk_thread_exit();
	}
	rc = ulmk_device_open(RX_PATH, &receiver);
	if (rc != ULMK_OK) {
		board_console_printf("open RX rc=%d\r\n", rc);
		goto close_sender;
	}
	rc = ulmk_can_set_filter(&receiver, FRAME_ID, ULMK_CAN_ID_MASK);
	if (rc != ULMK_OK) {
		board_console_printf("filter rc=%d\r\n", rc);
		goto close_receiver;
	}
	while (exchange(&sender, &receiver, seq++)) {
		rc = board_timer_sleep_us_checked(200000u);
		if (rc != ULMK_OK) {
			board_console_printf("sleep rc=%d\r\n", rc);
			break;
		}
	}
close_receiver:
	close_device(&receiver);
close_sender:
	close_device(&sender);
	ulmk_thread_exit();
}
/* doc:end root */
