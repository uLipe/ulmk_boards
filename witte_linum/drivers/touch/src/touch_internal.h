/* SPDX-License-Identifier: MIT */
#ifndef TOUCH_INTERNAL_H
#define TOUCH_INTERNAL_H

#include <ulmk/microkernel.h>
#include <touch.h>

#define TOUCH_MSG_WAIT		0x10u /* words[0]=timeout_ms */
#define TOUCH_MSG_READ_XY	0x11u /* -> x, y */
#define TOUCH_MSG_POLL		0x12u /* non-blocking; returns 1/0 + x,y */
#define TOUCH_MSG_INFO		0x13u
#define TOUCH_CAP_POINTER	(1u << 0)

extern ulmk_ep_t g_touch_ep;

static inline void touch_pack_wait(ulmk_msg_t *msg, uint32_t timeout_ms)
{
	msg->label = TOUCH_MSG_WAIT;
	msg->words[0] = timeout_ms;
}

static inline uint32_t touch_timeout(const ulmk_msg_t *msg)
{
	return msg->words[0];
}

static inline void touch_pack_reply(ulmk_msg_t *reply, int rc, uint16_t x, uint16_t y)
{
	reply->words[0] = (uint32_t)rc;
	reply->words[1] = x;
	reply->words[2] = y;
}

static inline void touch_pack_info(ulmk_msg_t *reply)
{
	touch_pack_reply(reply, ULMK_OK, ULMK_BOARD_DISPLAY_W, ULMK_BOARD_DISPLAY_H);
	reply->words[3] = TOUCH_CAP_POINTER;
}

static inline int touch_unpack_reply(const ulmk_msg_t *reply, uint32_t op,
				     uint16_t *x, uint16_t *y)
{
	int rc = (int32_t)reply->words[0];

	if ((op == TOUCH_MSG_READ_XY && rc == ULMK_OK) ||
	    (op == TOUCH_MSG_POLL && rc == 1)) {
		*x = (uint16_t)reply->words[1];
		*y = (uint16_t)reply->words[2];
	}
	return rc;
}

#endif /* TOUCH_INTERNAL_H */
