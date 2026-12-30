/* SPDX-License-Identifier: MIT */
/*
 * board_services.c — bring up drivers the board itself depends on.
 */
#include <ulmk/microkernel.h>
#ifdef ULMK_USERSPACE_DRIVERS
#include <ulmk/driver.h>
#endif
#include "board_config.h"
#include "board_services.h"
#include "board_console.h"
#include "board_timer.h"
#include "board_leds.h"
#include <pinmux.h>
#include <gpio.h>

void ulmk_board_hil_mark(uint32_t n);

static int start_result(ulmk_tid_t tid)
{
	if (tid == (ulmk_tid_t)ULMK_EPERM) {
		return ULMK_EPERM;
	}
	return tid == ULMK_TID_INVALID ? ULMK_ENOMEM : ULMK_OK;
}

static int start_console(const ulmk_boot_info_t *info)
{
	int rc;

	ulmk_board_hil_mark(1u);
	if (!ulmk_boot_resource(info, ULMK_RESOURCE_ID_ASCLIN0)) {
		ulmk_board_hil_mark(0x72u);
		return ULMK_ESRCH;
	}
	rc = start_result(pinmux_init(0u));
	if (rc != ULMK_OK) {
		ulmk_board_hil_mark(0x70u);
		return rc;
	}

	rc = start_result(board_console_start(info));
	if (rc != ULMK_OK) {
		ulmk_board_hil_mark(0x72u);
		return rc;
	}
	ulmk_board_hil_mark(2u);
	return ULMK_OK;
}

static int start_timer_and_leds(void)
{
	int rc;

	rc = board_timer_init();
	if (rc != ULMK_OK) {
		ulmk_board_hil_mark(0x71u);
		board_console_puts("board_services: STM0 map failed\n");
		return rc;
	}
	ulmk_board_hil_mark(3u);

	rc = start_result(gpio_init(0u));
	if (rc != ULMK_OK) {
		ulmk_board_hil_mark(0x73u);
		board_console_puts("board_services: GPIO start failed\n");
		return rc;
	}
	rc = board_leds_init();
	if (rc != ULMK_OK) {
		ulmk_board_hil_mark(0x74u);
		board_console_puts("board_services: LED setup failed\n");
	}
	return rc;
}

#ifdef ULMK_USERSPACE_DRIVERS
int ulmk_start_console(const struct ulmk_device_desc *desc, const ulmk_boot_info_t *info,
		       struct ulmk_device_binding *out)
{
	(void)desc;
	(void)out;
	return start_console(info);
}

int ulmk_start_base(const struct ulmk_device_desc *desc, const ulmk_boot_info_t *info,
		    struct ulmk_device_binding *out)
{
	(void)desc;
	(void)info;
	(void)out;
	return start_timer_and_leds();
}
#endif

int board_services_start(const ulmk_boot_info_t *info)
{
	int rc = start_console(info);

	return rc == ULMK_OK ? start_timer_and_leds() : rc;
}

void board_services_init(const ulmk_boot_info_t *info)
{
	if (board_services_start(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
}
