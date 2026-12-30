/* SPDX-License-Identifier: MIT */
#ifndef CAN_INTERNAL_H
#define CAN_INTERNAL_H

#include <string.h>
#include <ulmk/microkernel.h>
#include <can.h>

#define CAN_MSG_SEND	1u
#define CAN_MSG_RECV	2u

extern ulmk_ep_t g_can_eps[CAN_MAX];

/* STM32 messages store the octets in little-endian order. SEND and RECV
 * differ in the position of the DLC because a reply starts with status.
 */
static inline int can_pack_send(ulmk_msg_t *msg, const can_frame_t *frame)
{
	if (!frame || frame->id > 0x7ffu || frame->dlc > sizeof(frame->data)) {
		return ULMK_EINVAL;
	}
	msg->label = CAN_MSG_SEND;
	msg->words[0] = frame->id;
	msg->words[1] = frame->dlc;
	memcpy(&msg->words[2], frame->data, sizeof(frame->data));
	return ULMK_OK;
}

static inline int can_unpack_send(const ulmk_msg_t *msg, can_frame_t *frame)
{
	if (msg->words[0] > 0x7ffu || msg->words[1] > sizeof(frame->data)) {
		return ULMK_EINVAL;
	}
	frame->id = msg->words[0];
	frame->dlc = msg->words[1];
	memcpy(frame->data, &msg->words[2], sizeof(frame->data));
	return ULMK_OK;
}

static inline void can_pack_recv(ulmk_msg_t *msg, const can_frame_t *frame)
{
	msg->words[1] = ((uint32_t)frame->dlc << 16) | frame->id;
	memcpy(&msg->words[2], frame->data, sizeof(frame->data));
}

static inline int can_unpack_recv(const ulmk_msg_t *msg, can_frame_t *frame)
{
	uint32_t dlc = msg->words[1] >> 16;

	if (dlc > sizeof(frame->data) || (msg->words[1] & 0xf800u)) {
		return ULMK_EINVAL;
	}
	frame->id = msg->words[1] & 0x7ffu;
	frame->dlc = dlc;
	memcpy(frame->data, &msg->words[2], sizeof(frame->data));
	return ULMK_OK;
}

static inline void can_set_status(ulmk_msg_t *msg, int rc)
{
	msg->words[0] = (uint32_t)rc;
}

#endif /* CAN_INTERNAL_H */
