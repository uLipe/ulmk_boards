/* SPDX-License-Identifier: MIT */
#ifndef UL_GPSR_INTERNAL_H
#define UL_GPSR_INTERNAL_H

#include <gpsr.h>

#define GPSR_INSTANCES	1u
#define GPSR_OPEN	1u
#define GPSR_KICK	2u
#define GPSR_CLOSE	3u

extern ulmk_ep_t gpsr_eps[GPSR_INSTANCES];

static inline ulmk_msg_t gpsr_request(uint32_t command, ulmk_notif_t events)
{
	return (ulmk_msg_t){ .label = command, .words = { events } };
}

static inline ulmk_notif_t gpsr_events(const ulmk_msg_t *msg)
{
	return msg->words[0];
}

static inline void gpsr_reply(ulmk_msg_t *msg, int rc)
{
	msg->words[0] = (uint32_t)rc;
}

static inline int gpsr_result(const ulmk_msg_t *msg)
{
	return (int32_t)msg->words[0];
}

#endif
