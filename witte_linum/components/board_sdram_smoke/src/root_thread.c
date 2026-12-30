/* SPDX-License-Identifier: MIT */
/*
 * board_sdram_smoke — verify early FMC probe + ULMK_MMAP_SHARED R/W.
 */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include <ulmk_device.h>
#include "board_console.h"
#include "board_sdram.h"
#include "board_config.h"

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	const ulmk_boot_resource_t *ram;
	void *map;
	int ok;

	ram = ulmk_boot_resource(info, ULMK_RESOURCE_ID_SDRAM);
	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}

	board_console_puts("\r\n");
	board_console_puts("ulmk: Witte-Linum SDRAM smoke\r\n");

	if (!ram || ram->kind != ULMK_RESOURCE_SDRAM ||
	    ram->base != ULMK_BOARD_SDRAM_BASE || ram->size != ULMK_BOARD_SDRAM_SIZE) {
		board_console_puts("SDRAM: FAIL (early probe)\r\n");
		ulmk_thread_exit();
	}

	map = ulmk_mem_map((void *)ram->base, ram->size,
			   ULMK_PERM_READ | ULMK_PERM_WRITE,
			   ULMK_MMAP_SHARED);
	if ((uintptr_t)map != ram->base) {
		board_console_puts("SDRAM: FAIL (mmap)\r\n");
		ulmk_thread_exit();
	}
	board_console_puts("SDRAM: mmap ok\r\n");

	ok = board_sdram_ready();
	if (ok)
		board_console_puts("SDRAM: PASS\r\n");
	else
		board_console_puts("SDRAM: FAIL (probe)\r\n");

	for (;;)
		ulmk_thread_yield();
}
