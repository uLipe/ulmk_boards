/* SPDX-License-Identifier: MIT */
/*
 * board_i2c_scanner — Zephyr-style 7-bit I2C address scan on I2C0.
 */

#include <stdint.h>
#include <ulmk/microkernel.h>
#include <i2c.h>
#include "board_config.h"
#include "board_console.h"
#include "board_services.h"

#define I2C_NODE		0u

static void put_hex2(uint8_t v)
{
	/*
	 * Name the section: with -fdata-sections the TriCore backend calls a
	 * named const array's section ".hex", with no .rodata prefix, so no
	 * glob in the linker script claims it.  As an orphan it lands right
	 * after .bmhd — ahead of _start, whose address BMHD.STAD hardcodes.
	 */
	static const char hex[] __attribute__((section(".rodata.hex"))) =
		"0123456789abcdef";

	board_console_putc(hex[(v >> 4) & 0xFu]);
	board_console_putc(hex[v & 0xFu]);
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_tid_t tid;
	uint8_t addr;
	uint8_t col;
	uint32_t found;
	int rc;
	int failure = ULMK_OK;

	board_services_init(info);

	board_console_puts("\r\n");
	board_console_puts(
		"ulmk: TC275 Lite I2C scanner (I2C0 P15.4/P15.5)\r\n");

	tid = i2c_init(I2C_NODE, ULMK_BOARD_I2C0_BITRATE_HZ);
	if (tid == ULMK_TID_INVALID) {
		board_console_puts("i2c_init failed\r\n");
		ulmk_thread_exit();
	}

	board_console_puts(
		"     0  1  2  3  4  5  6  7  8  9  a  b  c  d  e  f\r\n");

	found = 0u;
	for (addr = 0u; addr < 0x80u; addr++) {
		col = (uint8_t)(addr & 0xFu);
		if (col == 0u) {
			put_hex2(addr);
			board_console_puts(": ");
		}

		if (addr == 0u) {
			board_console_puts("   ");
		} else if (failure != ULMK_OK) {
			board_console_puts(".. ");
		} else {
			/* I2C0 owns the 5 ms IRQ deadline and recovery. Never
			 * start a new address after an uncertain completion.
			 */
			rc = i2c_probe(I2C_NODE, addr);
			if (rc == ULMK_OK) {
				put_hex2(addr);
				board_console_putc(' ');
				found++;
			} else if (rc == ULMK_ESRCH) {
				board_console_puts("-- ");
			} else {
				failure = rc;
				board_console_puts(rc == ULMK_ETIMEOUT ? "TO " : "!! ");
			}
		}

		if (col == 0xFu) {
			board_console_puts("\r\n");
		}
	}

	if (failure != ULMK_OK) {
		board_console_printf("scan incomplete rc=%d (.. skipped)\r\n", failure);
	}
	board_console_printf("found %u device(s)\r\n", found);
	ulmk_thread_exit();
}
