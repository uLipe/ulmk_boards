/* SPDX-License-Identifier: MIT */
#ifndef ASCLIN_INTERNAL_H
#define ASCLIN_INTERNAL_H

#include <ulmk/microkernel.h>
#include <asclin.h>

#define ASCLIN_MSG_READY	0u
#define ASCLIN_MSG_TX_BYTE	1u
#define ASCLIN_MSG_RX_BYTE	2u
#define ASCLIN_MSG_RX_BYTE_NB	3u
#define ASCLIN_MSG_SET_BAUD	4u

extern ulmk_ep_t g_asclin_eps[ASCLIN_MAX];

static inline ulmk_msg_t asclin_request(uint32_t op, uint32_t arg)
{
	return (ulmk_msg_t){ .label = op, .words = { arg } };
}

static inline uint32_t asclin_arg(const ulmk_msg_t *msg)
{
	return msg->words[0];
}

static inline ulmk_msg_t asclin_reply(int status, uint8_t byte)
{
	return (ulmk_msg_t){ .words = { (uint32_t)status, byte } };
}

static inline int asclin_result(const ulmk_msg_t *msg, uint8_t *out)
{
	int rc = (int32_t)msg->words[0];

	if (rc == ULMK_OK && out) {
		*out = (uint8_t)msg->words[1];
	}
	return rc;
}

#endif /* ASCLIN_INTERNAL_H */
