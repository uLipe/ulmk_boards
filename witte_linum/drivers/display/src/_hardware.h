/* SPDX-License-Identifier: MIT */
#ifndef UL_DISPLAY_HARDWARE_H
#define UL_DISPLAY_HARDWARE_H

#include <display.h>
#include <screen/_hardware.h>
#include "board_cache.h"

struct screen_hw {
	void *ltdc;
	void *gpio;
	ulmk_notif_t vsync;
};

int display_hw_init(struct screen_hw *hw);
int display_hw_blank(struct screen_hw *hw, bool blank);
int display_hw_write(struct screen_hw *hw, uint32_t back, uint16_t x, uint16_t y,
		     const uint16_t *pixels, uint16_t count);
int display_hw_present(struct screen_hw *hw, uint32_t addr);

static inline int display_hw_prepare(struct screen_hw *hw, uint32_t back,
				     const ulmk_screen_rect_t *r)
{
	void *fb = (void *)(uintptr_t)back;

	(void)hw;
	if (!r) {
		return board_dcache_clean_invalidate(fb, DISPLAY_FB_BYTES);
	}
	return board_dcache_clean_invalidate_area(fb, DISPLAY_W * DISPLAY_BPP,
						  r->x, r->y, r->w, r->h, DISPLAY_BPP);
}

#endif
