/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "board_cache.h"
#include "display_internal.h"
#include "_hardware.h"
#include "../../common/_startup.h"

#define DISPLAY_STACK_SIZE	4096u

ulmk_ep_t g_display_ep;
static ulmk_notif_t vsync __attribute__((section(".user_bss")));
static uint32_t back __attribute__((section(".user_bss")));

static int swap(uint32_t phys)
{
	int rc;

	rc = display_hw_present(phys);
	if (rc != ULMK_OK) {
		/* Timeout does not cancel a pending reload. Neither FB is reusable. */
		back = 0u;
		return rc;
	}
	back = ULMK_BOARD_SDRAM_BASE;
	if (phys == back) {
		back += DISPLAY_FB_BYTES;
	}
	return ULMK_OK;
}

/* Each rect is cleaned synchronously; only the last requests a swap. */
static int submit(const ulmk_msg_t *msg)
{
	uint32_t addr = display_addr(msg);
	void *fb = (void *)(uintptr_t)addr;
	struct display_rect r;
	int last;
	int rc;

	if (!display_valid_fb(addr)) {
		return ULMK_EINVAL;
	}
	if (msg->label == DISPLAY_MSG_RECT) {
		last = display_unpack_rect(msg, &r);
		if (last < 0) {
			return last;
		}
		rc = board_dcache_clean_invalidate_area(fb, DISPLAY_W * DISPLAY_BPP,
						       r.x, r.y, r.w, r.h, DISPLAY_BPP);
		if (!last) {
			return rc;
		}
	} else {
		rc = board_dcache_clean_invalidate(fb, DISPLAY_FB_BYTES);
	}
	return rc == ULMK_OK ? swap(addr) : rc;
}

static int dispatch(ulmk_msg_t *msg)
{
	if (msg->label == DISPLAY_MSG_ON) {
		display_hw_on(display_enabled(msg));
		return ULMK_OK;
	}
	if (!back) {
		return ULMK_ECANCELED;
	}
	switch (msg->label) {
	case DISPLAY_MSG_INFO:
	case DISPLAY_MSG_WRITE:
		return ULMK_OK;
	case DISPLAY_MSG_PIXELS:
		return display_unpack_pixels(msg, (uint16_t *)(uintptr_t)back);
	case DISPLAY_MSG_FLIP:
		display_pack_frame(msg, back, NULL, 1);
		return submit(msg);
	case DISPLAY_MSG_RECT:
	case DISPLAY_MSG_PRESENT:
		return submit(msg);
	default:
		return ULMK_EINVAL;
	}
}

static void display_server(void *arg)
{
	ulmk_ep_t ep = (uintptr_t)arg;
	ulmk_msg_t msg;
	ulmk_tid_t sender;

	if (!report_startup(ep, display_hw_init(vsync))) {
		ulmk_thread_exit();
	}
	back = ULMK_BOARD_SDRAM_BASE + DISPLAY_FB_BYTES;
	for (;;) {
		ulmk_msg_t reply = {0};
		int result;

		if (ulmk_ep_recv(ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		result = dispatch(&msg);
		display_pack_reply(&reply, result,
				   msg.label == DISPLAY_MSG_WRITE && !result ? back : 0u);
		if (msg.label == DISPLAY_MSG_INFO && result == ULMK_OK) {
			display_pack_info(&reply);
		}
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

ulmk_ep_t display_ep(void)
{
	return g_display_ep;
}

ulmk_tid_t display_init(uint8_t mod)
{
	ulmk_thread_attr_t attr = {
		.name = "display",
		.entry = display_server,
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

	if (mod != 0u || g_display_ep != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	attr.arg = (void *)(uintptr_t)ep;
	tid = start_irq_driver(&attr, ep, ULMK_BOARD_IRQ_LTDC,
			       ULMK_BOARD_NVIC_LTDC, &vsync);
	if (tid == ULMK_TID_INVALID) {
		(void)ulmk_ep_destroy(ep);
		return tid;
	}
	g_display_ep = ep;
	return tid;
}
