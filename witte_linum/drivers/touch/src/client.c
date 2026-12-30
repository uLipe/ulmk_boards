/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "touch_internal.h"

static int touch_call(uint8_t n, ulmk_msg_t *msg, uint16_t *x, uint16_t *y)
{
	uint32_t op = msg->label;
	int ret;

	if (n >= TOUCH_MAX || (op != TOUCH_MSG_WAIT && (!x || !y))) {
		return ULMK_EINVAL;
	}
	if (g_touch_ep == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	ret = ulmk_ep_call(g_touch_ep, msg);
	return ret == ULMK_OK ? touch_unpack_reply(msg, op, x, y) : ret;
}

int touch_wait(uint8_t n, uint32_t timeout_ms)
{
	ulmk_msg_t msg = {0};

	touch_pack_wait(&msg, timeout_ms);
	return touch_call(n, &msg, NULL, NULL);
}

int touch_read_xy(uint8_t n, uint16_t *x, uint16_t *y)
{
	ulmk_msg_t msg = { .label = TOUCH_MSG_READ_XY };

	return touch_call(n, &msg, x, y);
}

int touch_poll(uint8_t n, uint16_t *x, uint16_t *y)
{
	ulmk_msg_t msg = { .label = TOUCH_MSG_POLL };

	return touch_call(n, &msg, x, y);
}
