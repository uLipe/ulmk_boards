/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "display_internal.h"

static int display_call(ulmk_msg_t *msg)
{
	int ret;

	if (g_display_ep == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	ret = ulmk_ep_call(g_display_ep, msg);
	return ret == ULMK_OK ? display_result(msg) : ret;
}

void *display_fb_base(void)
{
	void *base = (void *)(uintptr_t)ULMK_BOARD_SDRAM_BASE;
	void *map;

	map = ulmk_mem_map(base, DISPLAY_FB_MAP_SIZE,
			   ULMK_PERM_READ | ULMK_PERM_WRITE, ULMK_MMAP_SHARED);
	return map == base ? map : NULL;
}

uint16_t *display_fb(unsigned idx)
{
	if (idx > 1u) {
		return NULL;
	}
	return (uint16_t *)(ULMK_BOARD_SDRAM_BASE + (uintptr_t)idx * DISPLAY_FB_BYTES);
}

int display_present_rects(const void *fb, const struct display_rect *rects,
			  uint32_t count)
{
	ulmk_msg_t msg = {0};
	uint32_t i;
	int rc;

	if (!display_valid_fb((uintptr_t)fb) || (count && !rects)) {
		return ULMK_EINVAL;
	}
	if (!count) {
		display_pack_frame(&msg, (uint32_t)(uintptr_t)fb, NULL, 1);
		return display_call(&msg);
	}
	for (i = 0u; i < count; i++) {
		const struct display_rect *r = &rects[i];

		if (!display_valid_rect(r->x, r->y, r->w, r->h)) {
			return ULMK_EINVAL;
		}
		/* Inline geometry: the server cannot dereference the client's list. */
		display_pack_frame(&msg, (uint32_t)(uintptr_t)fb, r, i == count - 1u);
		rc = display_call(&msg);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	return ULMK_OK;
}

int display_present(const void *fb)
{
	return display_present_rects(fb, NULL, 0u);
}

uint16_t *display_write(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
	ulmk_msg_t msg = {0};
	int ret;

	if (x != 0u || y != 0u || w != DISPLAY_W || h != DISPLAY_H) {
		return NULL;
	}
	display_pack_write(&msg);
	ret = display_call(&msg);
	if (ret != ULMK_OK || !display_valid_fb(display_addr(&msg))) {
		return NULL;
	}
	return (uint16_t *)(uintptr_t)display_addr(&msg);
}

int display_flip(void)
{
	ulmk_msg_t msg = {0};

	msg.label = DISPLAY_MSG_FLIP;
	return display_call(&msg);
}

int display_on(int on)
{
	ulmk_msg_t msg = {0};

	display_pack_on(&msg, on);
	return display_call(&msg);
}
