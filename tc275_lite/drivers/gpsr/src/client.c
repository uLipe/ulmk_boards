/* SPDX-License-Identifier: MIT */
#include "_gpsr.h"

static int request(uint8_t index, uint32_t command, ulmk_notif_t events)
{
	ulmk_msg_t msg = gpsr_request(command, events);
	int rc;

	if (index >= GPSR_INSTANCES || gpsr_eps[index] == ULMK_EP_INVALID) {
		return ULMK_EINVAL;
	}
	rc = ulmk_ep_call_timeout(gpsr_eps[index], &msg, 1000u);
	return rc == ULMK_OK ? gpsr_result(&msg) : rc;
}

int gpsr_open(uint8_t index, ulmk_notif_t events)
{
	return request(index, GPSR_OPEN, events);
}

int gpsr_kick(uint8_t index)
{
	return request(index, GPSR_KICK, ULMK_NOTIF_INVALID);
}

int gpsr_close(uint8_t index)
{
	return request(index, GPSR_CLOSE, ULMK_NOTIF_INVALID);
}
