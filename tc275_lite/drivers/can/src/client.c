/* SPDX-License-Identifier: MIT */
#include "can_internal.h"

static uint32_t g_can_last_diag;

uint32_t can_last_diag(void)
{
	return g_can_last_diag;
}

int can_send(uint8_t n, const can_frame_t *frame)
{
	ulmk_msg_t msg;
	int rc;

	if (!frame || n >= CAN_MAX || g_can_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	rc = can_pack_send(&msg, frame);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = ulmk_ep_call(g_can_eps[n], &msg);
	return rc == ULMK_OK ? can_status(&msg, &g_can_last_diag) : rc;
}

int can_recv(uint8_t n, can_frame_t *frame)
{
	ulmk_msg_t msg = can_recv_request();
	int rc;

	if (!frame || n >= CAN_MAX || g_can_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	rc = ulmk_ep_call(g_can_eps[n], &msg);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = can_status(&msg, NULL);
	return rc == ULMK_OK ? can_unpack_recv(&msg, frame) : rc;
}
