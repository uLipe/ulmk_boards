/* SPDX-License-Identifier: MIT */
#include "can_internal.h"

static int can_call(uint8_t n, ulmk_msg_t *msg)
{
	int rc;

	if (n >= CAN_MAX || g_can_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	rc = ulmk_ep_call(g_can_eps[n], msg);
	return rc == ULMK_OK ? can_status(msg, NULL) : rc;
}

int can_send(uint8_t n, const can_frame_t *frame)
{
	ulmk_msg_t msg;
	int rc;

	rc = can_pack_send(&msg, frame);
	return rc == ULMK_OK ? can_call(n, &msg) : rc;
}

int can_recv(uint8_t n, can_frame_t *frame)
{
	ulmk_msg_t msg = can_recv_request();
	int ret;

	if (!frame) {
		return ULMK_EINVAL;
	}
	ret = can_call(n, &msg);
	return ret == ULMK_OK ? can_unpack_recv(&msg, frame) : ret;
}
