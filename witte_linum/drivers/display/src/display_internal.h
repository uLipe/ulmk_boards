/* SPDX-License-Identifier: MIT */
#ifndef DISPLAY_INTERNAL_H
#define DISPLAY_INTERNAL_H

#include <ulmk/microkernel.h>
#include <display.h>

#define DISPLAY_MSG_WRITE	0x10u /* -> phys of back buffer */
#define DISPLAY_MSG_FLIP	0x11u
#define DISPLAY_MSG_ON		0x12u
#define DISPLAY_MSG_INFO	0x13u
#define DISPLAY_MSG_PIXELS	0x15u
#define DISPLAY_MSG_PRESENT	0x16u /* words[1]=phys */
#define DISPLAY_MSG_RECT	0x17u /* last, phys, x, y, w, h */

#define DISPLAY_RGB565		1u
#define DISPLAY_CAP_DIRECT	(1u << 0)
#define DISPLAY_CAP_VSYNC	(1u << 1)

extern ulmk_ep_t g_display_ep;

static inline int display_valid_fb(uintptr_t addr)
{
	return addr == ULMK_BOARD_SDRAM_BASE ||
	       addr == ULMK_BOARD_SDRAM_BASE + DISPLAY_FB_BYTES;
}

static inline int display_valid_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
	return x < DISPLAY_W && y < DISPLAY_H && w && h &&
	       w <= DISPLAY_W - x && h <= DISPLAY_H - y;
}

static inline void display_pack_frame(ulmk_msg_t *msg, uint32_t addr,
				      const struct display_rect *r, int last)
{
	msg->words[1] = addr;
	if (!r) {
		msg->label = DISPLAY_MSG_PRESENT;
		return;
	}
	msg->label = DISPLAY_MSG_RECT;
	msg->words[0] = last;
	msg->words[2] = r->x;
	msg->words[3] = r->y;
	msg->words[4] = r->w;
	msg->words[5] = r->h;
}

static inline void display_pack_write(ulmk_msg_t *msg)
{
	msg->label = DISPLAY_MSG_WRITE;
	msg->words[0] = 0u;
	msg->words[1] = 0u;
	msg->words[2] = DISPLAY_W;
	msg->words[3] = DISPLAY_H;
}

static inline uint32_t display_addr(const ulmk_msg_t *msg)
{
	return msg->words[1];
}

static inline int display_unpack_rect(const ulmk_msg_t *msg, struct display_rect *r)
{
	const uint32_t *p = msg->words;

	if (p[0] > 1u || !display_valid_rect(p[2], p[3], p[4], p[5])) {
		return ULMK_EINVAL;
	}
	*r = (struct display_rect){ .x = p[2], .y = p[3], .w = p[4], .h = p[5] };
	return (int)p[0];
}

static inline void display_pack_on(ulmk_msg_t *msg, int on)
{
	msg->label = DISPLAY_MSG_ON;
	msg->words[0] = on ? 1u : 0u;
}

static inline int display_enabled(const ulmk_msg_t *msg)
{
	return msg->words[0] != 0u;
}

static inline void display_pack_info(ulmk_msg_t *reply)
{
	reply->words[1] = DISPLAY_W | (DISPLAY_H << 16);
	reply->words[2] = DISPLAY_RGB565;
	reply->words[3] = DISPLAY_CAP_DIRECT | DISPLAY_CAP_VSYNC;
	reply->words[4] = ULMK_BOARD_SDRAM_BASE;
	reply->words[5] = DISPLAY_FB_MAP_SIZE;
}

static inline int display_unpack_pixels(const ulmk_msg_t *msg, uint16_t *fb)
{
	uint32_t x = msg->words[0] & UINT16_MAX;
	uint32_t y = msg->words[0] >> 16;
	uint32_t count = msg->words[1];
	uint32_t i;

	if (count > 8u || !display_valid_rect(x, y, count, 1u)) {
		return ULMK_EINVAL;
	}
	for (i = 0u; i < count; i++) {
		uint32_t pair = msg->words[2u + i / 2u];

		fb[y * DISPLAY_W + x + i] = (uint16_t)(pair >> ((i & 1u) * 16u));
	}
	return ULMK_OK;
}

static inline void display_pack_reply(ulmk_msg_t *reply, int rc, uint32_t addr)
{
	reply->words[0] = (uint32_t)rc;
	reply->words[1] = addr;
}

static inline int display_result(const ulmk_msg_t *reply)
{
	return (int32_t)reply->words[0];
}

#endif /* DISPLAY_INTERNAL_H */
