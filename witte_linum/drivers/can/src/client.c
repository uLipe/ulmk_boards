/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "can_internal.h"
#include "../../common/_scalar.h"

static int can_call(uint8_t n, ulmk_msg_t *msg)
{
	if (n >= CAN_MAX) {
		return ULMK_ESRCH;
	}
	return scalar_call(g_can_eps[n], msg, NULL);
}

int can_send(uint8_t n, const can_frame_t *frame)
{
	ulmk_msg_t msg = {0};
	int rc;

	rc = can_pack_send(&msg, frame);
	return rc == ULMK_OK ? can_call(n, &msg) : rc;
}

int can_recv(uint8_t n, can_frame_t *frame)
{
	ulmk_msg_t msg = {0};
	int ret;

	if (!frame) {
		return ULMK_EINVAL;
	}
	msg.label = CAN_MSG_RECV;
	ret = can_call(n, &msg);
	return ret == ULMK_OK ? can_unpack_recv(&msg, frame) : ret;
}
