/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include <ulmk_device.h>
#include <qspi.h>
#include "board_console.h"

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_dev_t flash;
	uint32_t args[4] = { 0 };
	uint8_t vendor;
	uint32_t sr;
	uint32_t cr;
	int ret;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	board_console_puts("\r\nqspi jedec\r\n");

	if (ulmk_device_open("/dev/qspi0", &flash) != ULMK_OK) {
		board_console_puts("qspi open failed\r\n");
		ulmk_thread_exit();
	}

	ret = ulmk_ioctl(&flash, QSPI_IOCTL_JEDEC, args, 4u);
	sr = args[2];
	cr = args[3];
	if (ret != ULMK_OK) {
		board_console_printf("qspi jedec failed %d sr=%08x cr=%08x\r\n",
				     ret, sr, cr);
		ulmk_thread_exit();
	}
	vendor = (uint8_t)args[1];
	board_console_printf("QSPI JEDEC: %02x %02x %02x\r\n", vendor,
			     (args[1] >> 8) & 0xffu, (args[1] >> 16) & 0xffu);
	/*
	 * Transfer-complete path is up when CR.EN stays set after the xfer.
	 * Winbond/Macronix/GigaDevice IDs → full PASS; else TC OK (check NOR).
	 */
	if (vendor == 0xEFu || vendor == 0xC2u || vendor == 0xC8u) {
		board_console_puts("QSPI: PASS\r\n");
	} else if ((cr & 1u) != 0u) {
		board_console_puts("QSPI: TC OK\r\n");
	} else {
		board_console_puts("QSPI: FAIL\r\n");
	}

	for (;;) {
		ulmk_thread_yield();
	}
}
