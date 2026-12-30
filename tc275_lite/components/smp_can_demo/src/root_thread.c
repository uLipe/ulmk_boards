/* SPDX-License-Identifier: MIT */
/*
 * smp_can_demo — SMP CAN loopback + dual LED traffic markers (TC275 Lite).
 *
 * CPU0 TX thread: send frames, toggle LED1, print affinity.
 * CPU1 RX thread: recv/decode frames, toggle LED2, print affinity.
 *
 * The CAN server processes one ep_call at a time and blocks inside RECV on
 * ulmk_notif_wait.  Crossing a concurrent SEND creates a deadlock, so the
 * demo hands off one frame at a time after completing each console line.
 *
 * Build: --enable-smp --component smp_can_demo
 * UART:  often /dev/ttyUSB1 on kits that also expose an ESP adapter on USB0.
 */

#include <stdint.h>
#include <ulmk/can.h>
#include <ulmk/microkernel.h>
#include <ulmk/linker.h>
#include "board_console.h"
#include "board_leds.h"
#include "board_timer.h"

#define CAN_ID			0x321u
#define PERIOD_US		200000u	/* 5 Hz */

static ULMK_PRIVATE ulmk_notif_t frame_ready;
static ULMK_PRIVATE ulmk_notif_t frame_consumed;

static int handoff(void)
{
	uint32_t bits;
	int rc;

	rc = ulmk_notif_signal(frame_ready, 1u);
	if (rc != ULMK_OK) {
		return rc;
	}
	/* A lost peer must not allow the next SEND to overwrite this frame. */
	return ulmk_notif_wait_timeout(frame_consumed, 1u, &bits, 1000u);
}

static void thr_tx_cpu0(void *arg)
{
	ulmk_dev_t dev;
	ulmk_can_frame_t tx;
	uint32_t seq;
	int rc;

	(void)arg;

	if (ulmk_device_open("/dev/can0", &dev) != ULMK_OK ||
	    ulmk_can_set_filter(&dev, CAN_ID, ULMK_CAN_ID_MASK) != ULMK_OK) {
		board_console_puts("smp_can_demo: FAIL TX setup\r\n");
		ulmk_thread_exit();
	}
	seq = 0u;
	tx.id = CAN_ID;
	tx.dlc = 8u;
	for (;;) {
		tx.data[0] = (uint8_t)(seq & 0xFFu);
		tx.data[1] = (uint8_t)((seq >> 8) & 0xFFu);
		tx.data[2] = (uint8_t)((seq >> 16) & 0xFFu);
		tx.data[3] = (uint8_t)((seq >> 24) & 0xFFu);
		tx.data[4] = 0xC0u;
		tx.data[5] = 0xCAu;
		tx.data[6] = 0xFEu;
		tx.data[7] = (uint8_t)ulmk_cpu_id();

		rc = ulmk_can_send(&dev, &tx);
		if (rc != ULMK_OK) {
			board_console_printf(
				"smp_can_demo: can_send rc=%d\r\n", rc);
		} else {
			board_console_printf(
				"smp_can_demo: CPU%u TX id=0x%X dlc=%u data=%02X %02X %02X %02X %02X %02X %02X %02X\r\n",
				ulmk_cpu_id(), tx.id, (uint32_t)tx.dlc,
				(uint32_t)tx.data[0], (uint32_t)tx.data[1],
				(uint32_t)tx.data[2], (uint32_t)tx.data[3],
				(uint32_t)tx.data[4], (uint32_t)tx.data[5],
				(uint32_t)tx.data[6], (uint32_t)tx.data[7]);
			(void)board_leds_toggle(BOARD_LED_1);
			rc = handoff();
			if (rc != ULMK_OK) {
				board_console_printf("smp_can_demo: handoff failed rc=%d\r\n", rc);
				ulmk_thread_exit();
			}
		}
		seq++;
		if (board_timer_sleep_us_checked(PERIOD_US) != ULMK_OK) {
			ulmk_thread_exit();
		}
	}
}

static void thr_rx_cpu1(void *arg)
{
	ulmk_dev_t dev;
	ulmk_can_frame_t rx;
	uint32_t bits;
	uint32_t seq;
	int rc;

	(void)arg;

	if (ulmk_device_open("/dev/can0", &dev) != ULMK_OK) {
		board_console_puts("smp_can_demo: FAIL RX open\r\n");
		ulmk_thread_exit();
	}
	for (;;) {
		if (ulmk_notif_wait(frame_ready, 1u, &bits) != ULMK_OK) {
			ulmk_thread_exit();
		}

		rc = ulmk_can_recv(&dev, &rx);
		if (rc != ULMK_OK) {
			board_console_printf(
				"smp_can_demo: can_recv rc=%d\r\n", rc);
			ulmk_thread_exit();
		}

		board_console_printf(
			"smp_can_demo: CPU1 RX id=0x%X dlc=%u data=%02X %02X %02X %02X %02X %02X %02X %02X\r\n",
			rx.id, (uint32_t)rx.dlc,
			(uint32_t)rx.data[0], (uint32_t)rx.data[1],
			(uint32_t)rx.data[2], (uint32_t)rx.data[3],
			(uint32_t)rx.data[4], (uint32_t)rx.data[5],
			(uint32_t)rx.data[6], (uint32_t)rx.data[7]);

		if (rx.id == CAN_ID && rx.dlc >= 8u) {
			seq = (uint32_t)rx.data[0] |
			      ((uint32_t)rx.data[1] << 8) |
			      ((uint32_t)rx.data[2] << 16) |
			      ((uint32_t)rx.data[3] << 24);
			board_console_printf(
				"smp_can_demo: CPU%u decoded seq=%u src_cpu=%u\r\n",
				ulmk_cpu_id(), seq, (uint32_t)rx.data[7]);
		}
		(void)board_leds_toggle(BOARD_LED_2);
		if (ulmk_notif_signal(frame_consumed, 1u) != ULMK_OK) {
			ulmk_thread_exit();
		}
	}
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_thread_attr_t attr = { .caps = ULMK_CAP_NONE };
	ulmk_tid_t tid;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}

	board_console_puts("\r\n");
	board_console_puts("ulmk: smp_can_demo (CPU0 TX / CPU1 RX, LBM)\r\n");

	if (ulmk_cpu_id() != 0u) {
		board_console_puts("smp_can_demo: FAIL root not on CPU0\r\n");
		ulmk_thread_exit();
	}

	(void)board_leds_set(BOARD_LED_1, 0);
	(void)board_leds_set(BOARD_LED_2, 0);
	frame_ready = ulmk_notif_create();
	frame_consumed = ulmk_notif_create();
	if (!frame_ready || !frame_consumed) {
		board_console_puts("smp_can_demo: FAIL handoff notifications\r\n");
		ulmk_thread_exit();
	}

	attr.name       = "can_rx1";
	attr.entry      = thr_rx_cpu1;
	attr.arg        = NULL;
	attr.priority   = 5u;
	attr.stack_size = 2048u;
	attr.privilege  = ULMK_PRIV_USER;
	attr.cpu        = 1u;
	tid = ulmk_thread_create(&attr);
	if (!tid || (int32_t)tid == ULMK_EPERM) {
		board_console_puts("smp_can_demo: FAIL spawn RX\r\n");
		ulmk_thread_exit();
	}

	attr.name       = "can_tx0";
	attr.entry      = thr_tx_cpu0;
	attr.priority   = 6u;
	attr.cpu        = 0u;
	tid = ulmk_thread_create(&attr);
	if (!tid || (int32_t)tid == ULMK_EPERM) {
		board_console_puts("smp_can_demo: FAIL spawn TX\r\n");
		ulmk_thread_exit();
	}

	ulmk_thread_exit();
}
