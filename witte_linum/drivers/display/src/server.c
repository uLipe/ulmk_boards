/* SPDX-License-Identifier: MIT */
#include <display.h>
#include "_hardware.h"
#include "../../common/_startup.h"

#define DISPLAY_STACK_SIZE	4096u

static const struct screen_hardware ops = {
	.info = {
		.width = DISPLAY_W, .height = DISPLAY_H,
		.format = ULMK_SCREEN_RGB565,
		.caps = ULMK_SCREEN_CAP_DIRECT | ULMK_SCREEN_CAP_VSYNC,
	},
	.base = ULMK_BOARD_SDRAM_BASE,
	.size = DISPLAY_FB_MAP_SIZE,
	.init = display_hw_init,
	.blank = display_hw_blank,
	.write = display_hw_write,
	.prepare = display_hw_prepare,
	.present = display_hw_present,
};

static struct screen_hw controller __attribute__((section(".user_bss")));
static struct screen_server server __attribute__((section(".user_bss")));
static ulmk_ep_t published __attribute__((section(".user_bss")));

ulmk_ep_t display_ep(void)
{
	return published;
}

ulmk_tid_t display_init(uint8_t mod)
{
	ulmk_thread_attr_t attr = {
		.name = "display",
		.entry = screen_server,
		.arg = &server,
		.priority = 2u,
		.stack_size = DISPLAY_STACK_SIZE,
		.privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_MAP_SHARED | ULMK_CAP_IRQ,
		.resource_mask = (UINT64_C(1) << ULMK_RESOURCE_ID_GPIO) |
				 (UINT64_C(1) << ULMK_RESOURCE_ID_LTDC) |
				 (UINT64_C(1) << ULMK_RESOURCE_ID_SDRAM),
	};
	ulmk_ep_t ep;
	ulmk_tid_t tid;

	if (mod != 0u || published != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	server = (struct screen_server){ .ep = ep, .hw = &controller, .ops = &ops };
	tid = start_irq_driver(&attr, ep, ULMK_BOARD_IRQ_LTDC,
			       ULMK_BOARD_NVIC_LTDC, &controller.vsync);
	if (tid == ULMK_TID_INVALID) {
		(void)ulmk_ep_destroy(ep);
		return tid;
	}
	published = ep;
	return tid;
}
