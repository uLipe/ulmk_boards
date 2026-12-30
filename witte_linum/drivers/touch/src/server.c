/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <input/_hardware.h>
#include <touch.h>
#include <ulmk/microkernel.h>
#include "_hardware.h"
#include "../../common/_startup.h"

#define TOUCH_STACK_SIZE	2048u

static ulmk_ep_t published_ep __attribute__((section(".user_bss")));
static struct input_source source __attribute__((section(".user_bss")));
static struct touch_hw hw __attribute__((section(".user_bss")));

ulmk_ep_t touch_ep(void)
{
	return published_ep;
}

ulmk_tid_t touch_init(uint8_t n)
{
	ulmk_thread_attr_t attr = {
		.name = "touch",
		.entry = input_server,
		.arg = &source,
		.priority = 2u,
		.stack_size = TOUCH_STACK_SIZE,
		.privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
		.resource_mask = (UINT64_C(1) << ULMK_RESOURCE_ID_GPIO) |
				 (UINT64_C(1) << ULMK_RESOURCE_ID_EXTI) |
				 (UINT64_C(1) << ULMK_RESOURCE_ID_SYSCFG),
	};
	ulmk_ep_t ep;
	ulmk_tid_t tid;

	if (n != 0u || published_ep != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	source = (struct input_source){
		.ep = ep,
		.ctx = &hw,
		.init = touch_hw_init,
		.wait = touch_hw_wait,
		.pointer = touch_hw_sample,
		.width = ULMK_BOARD_DISPLAY_W,
		.height = ULMK_BOARD_DISPLAY_H,
	};
	tid = start_irq_driver(&attr, ep, ULMK_BOARD_IRQ_TOUCH_EXTI,
			       ULMK_BOARD_NVIC_EXTI9_5, &hw.notif);
	if (tid == ULMK_TID_INVALID) {
		(void)ulmk_ep_destroy(ep);
		return ULMK_TID_INVALID;
	}
	published_ep = ep;
	return tid;
}
