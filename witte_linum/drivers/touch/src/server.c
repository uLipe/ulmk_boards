/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "_hardware.h"
#include "touch_internal.h"
#include "../../common/_startup.h"

#define TOUCH_STACK_SIZE	2048u

ulmk_ep_t g_touch_ep;
static ulmk_notif_t touch_notif __attribute__((section(".user_bss")));

static void dispatch(const ulmk_msg_t *msg, ulmk_msg_t *reply)
{
	uint16_t x = 0u;
	uint16_t y = 0u;
	int rc;

	switch (msg->label) {
	case TOUCH_MSG_INFO:
		touch_pack_info(reply);
		return;
	case TOUCH_MSG_WAIT:
		rc = touch_hw_wait(touch_notif, touch_timeout(msg));
		break;
	case TOUCH_MSG_READ_XY:
	case TOUCH_MSG_POLL:
		rc = touch_hw_sample(&x, &y, msg->label == TOUCH_MSG_POLL);
		if (rc >= 0 && msg->label == TOUCH_MSG_READ_XY) {
			rc = rc ? ULMK_OK : ULMK_ESRCH;
		}
		break;
	default:
		rc = ULMK_EINVAL;
		break;
	}
	touch_pack_reply(reply, rc, x, y);
}

static void touch_server(void *arg)
{
	ulmk_ep_t ep = (uintptr_t)arg;
	ulmk_msg_t msg;
	ulmk_tid_t sender;

	if (!report_startup(ep, touch_hw_init())) {
		ulmk_thread_exit();
	}
	for (;;) {
		ulmk_msg_t reply = {0};

		if (ulmk_ep_recv(ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		dispatch(&msg, &reply);
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

ulmk_ep_t touch_ep(void)
{
	return g_touch_ep;
}

ulmk_tid_t touch_init(uint8_t n)
{
	ulmk_thread_attr_t attr = {
		.name = "touch",
		.entry = touch_server,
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

	if (n != 0u || g_touch_ep != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	attr.arg = (void *)(uintptr_t)ep;
	tid = start_irq_driver(&attr, ep, ULMK_BOARD_IRQ_TOUCH_EXTI,
			       ULMK_BOARD_NVIC_EXTI9_5, &touch_notif);
	if (tid == ULMK_TID_INVALID) {
		(void)ulmk_ep_destroy(ep);
		return ULMK_TID_INVALID;
	}
	g_touch_ep = ep;
	return tid;
}
