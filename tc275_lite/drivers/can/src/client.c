/* SPDX-License-Identifier: MIT */
#include <ulmk/microkernel.h>
#include "can_internal.h"

static uint32_t g_can_last_diag;

uint32_t can_last_diag(void)
{
	return g_can_last_diag;
}

int can_send(uint8_t n, const can_frame_t *frame)
{
	ulmk_msg_t msg = {0};
	int rc;

	if (!frame || n >= CAN_MAX || g_can_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	if (frame->dlc > sizeof(frame->data)) {
		return ULMK_EINVAL;
	}
	can_pack_send(&msg, frame);
	rc = ulmk_ep_call(g_can_eps[n], &msg);
	if (rc != ULMK_OK) {
		return rc;
	}
	g_can_last_diag = msg.words[1];
	return (int)(int32_t)msg.words[0];
}

int can_recv(uint8_t n, can_frame_t *frame)
{
	ulmk_msg_t msg = { .label = CAN_MSG_RECV };
	int rc;

	if (!frame || n >= CAN_MAX || g_can_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	rc = ulmk_ep_call(g_can_eps[n], &msg);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = (int)(int32_t)msg.words[0];
	if (rc == ULMK_OK) {
		can_unpack_recv(&msg, frame);
	}
	return rc;
}
