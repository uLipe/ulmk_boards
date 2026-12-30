/* SPDX-License-Identifier: MIT */
#include <display.h>
#include <screen/_protocol.h>

static ulmk_dev_t device(void)
{
	return (ulmk_dev_t){
		.ep = display_ep(),
		.class = ULMK_DEV_CLASS_SCREEN,
		.flags = ULMK_DEV_F_PURE,
	};
}

void *display_fb_base(void)
{
	ulmk_dev_t dev = device();
	ulmk_screen_buffers_t buffers;

	return ulmk_screen_map(&dev, &buffers) == ULMK_OK ? buffers.fb[0] : NULL;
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
	ulmk_dev_t dev = device();
	uint32_t i;

	if (dev.ep == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	if (!count) {
		return ulmk_screen_present_rects(&dev, fb, NULL, 0u);
	}
	if (!rects) {
		return ULMK_EINVAL;
	}
	for (i = 0u; i < count; i++) {
		const struct display_rect *r = &rects[i];
		ulmk_screen_rect_t rect = { r->x, r->y, r->w, r->h };
		int rc = screen_submit_rect(&dev, fb, &rect, i == count - 1u);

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
	ulmk_dev_t dev = device();
	ulmk_screen_buffers_t buffers = {
		.info = { .width = w, .height = h, .caps = ULMK_SCREEN_CAP_DIRECT },
		.fb = { display_fb(0u), display_fb(1u) },
	};
	uint16_t *back;

	if (x || y || w != DISPLAY_W || h != DISPLAY_H) {
		return NULL;
	}
	return ulmk_screen_back(&dev, &buffers, &back) == ULMK_OK ? back : NULL;
}

int display_flip(void)
{
	ulmk_dev_t dev = device();

	return dev.ep == ULMK_EP_INVALID ? ULMK_ESRCH : ulmk_screen_present(&dev);
}

int display_on(int on)
{
	ulmk_dev_t dev = device();

	return dev.ep == ULMK_EP_INVALID ? ULMK_ESRCH : ulmk_screen_blank(&dev, !on);
}
