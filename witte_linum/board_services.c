/* SPDX-License-Identifier: MIT */
#include <ulmk/microkernel.h>
#include "board_services.h"
#include "board_console.h"
#include "board_timer.h"
#include "board_leds.h"
#include <display.h>
#include <gpio.h>
#include <i2c.h>
#include <pinmux.h>
#include <pwm.h>
#include <touch.h>

static int start_display(void)
{
	int rc;

	if (display_init(0u) == ULMK_TID_INVALID) {
		return ULMK_ENOMEM;
	}
	rc = display_on(1);
	if (rc != ULMK_OK) {
		return rc;
	}
	if (pwm_init(0u) == ULMK_TID_INVALID) {
		return ULMK_ENOMEM;
	}
	rc = pwm_config(ULMK_BOARD_PWM_BACKLIGHT, 1000u, 800u);
	if (rc != ULMK_OK) {
		return rc;
	}
	return pwm_enable(ULMK_BOARD_PWM_BACKLIGHT, 1);
}

static int start_touch(void)
{
	int rc;

	/* i2c_init starts DMA; a successful probe confirms controller startup. */
	if (i2c_init(0u, ULMK_BOARD_I2C_BITRATE_HZ) == ULMK_TID_INVALID) {
		return ULMK_ENOMEM;
	}
	rc = i2c_probe(0u, ULMK_BOARD_TOUCH_ADDR7);
	if (rc != ULMK_OK) {
		return rc;
	}
	if (touch_init(0u) == ULMK_TID_INVALID) {
		return ULMK_ENOMEM;
	}
	return ULMK_OK;
}

static int start_panel(const ulmk_boot_info_t *info, uint32_t services)
{
	const ulmk_boot_resource_t *ram;
	int rc;

	if (services & BOARD_PANEL_DISPLAY) {
		ram = ulmk_boot_resource(info, ULMK_RESOURCE_ID_SDRAM);
		if (!ulmk_boot_resource(info, ULMK_RESOURCE_ID_LTDC) ||
		    !ram || ram->kind != ULMK_RESOURCE_SDRAM ||
		    ram->base != ULMK_BOARD_SDRAM_BASE ||
		    ram->size != DISPLAY_FB_MAP_SIZE) {
			return ULMK_ESRCH;
		}
	}
	rc = board_timer_init();
	if (rc != ULMK_OK) {
		return rc;
	}
	if (pinmux_init(0u) == ULMK_TID_INVALID) {
		return ULMK_ENOMEM;
	}
	if (services & BOARD_PANEL_TOUCH) {
		rc = start_touch();
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	if (services & BOARD_PANEL_DISPLAY) {
		return start_display();
	}
	return ULMK_OK;
}

int board_panel_init(const ulmk_boot_info_t *info, uint32_t services)
{
	int rc;

	if (!services || (services & ~(BOARD_PANEL_DISPLAY | BOARD_PANEL_TOUCH))) {
		return ULMK_EINVAL;
	}
	/* Never send diagnostics to an endpoint whose server failed to spawn. */
	if (board_console_start(info) == ULMK_TID_INVALID) {
		return ULMK_ENOMEM;
	}
	rc = start_panel(info, services);
	if (rc != ULMK_OK) {
		board_console_printf("panel init services=%u err=%d\r\n", services, rc);
	}
	return rc;
}

int board_services_start(const ulmk_boot_info_t *info)
{
	int rc;

	if (board_console_start(info) == ULMK_TID_INVALID) {
		return ULMK_ENOMEM;
	}
	rc = board_timer_init();
	if (rc != ULMK_OK) {
		return rc;
	}
	if (pinmux_init(0u) == ULMK_TID_INVALID || gpio_init(0u) == ULMK_TID_INVALID) {
		return ULMK_ENOMEM;
	}
	return board_leds_init();
}

void board_services_init(const ulmk_boot_info_t *info)
{
	if (board_services_start(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
}
