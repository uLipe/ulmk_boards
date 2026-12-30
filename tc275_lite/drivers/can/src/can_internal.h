/* SPDX-License-Identifier: MIT */
#ifndef CAN_INTERNAL_H
#define CAN_INTERNAL_H

#include <ulmk/microkernel.h>
#include <can.h>

#define CAN_MSG_SEND	1u
#define CAN_MSG_RECV	2u

extern ulmk_ep_t g_can_eps[CAN_MAX];

static inline void can_pack_status(ulmk_msg_t *reply, int rc)
{
	reply->words[0] = (uint32_t)rc;
}

static inline int can_status(const ulmk_msg_t *reply, uint32_t *diag)
{
	if (diag) {
		*diag = reply->words[1];
	}
	return (int32_t)reply->words[0];
}

static inline void can_pack_diag(ulmk_msg_t *reply, uint32_t diag)
{
	reply->words[1] = diag;
}

static inline uint32_t can_pack_word(const uint8_t *data)
{
	return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
	       ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static inline void can_unpack_word(uint32_t word, uint8_t *data)
{
	data[0] = (uint8_t)word;
	data[1] = (uint8_t)(word >> 8);
	data[2] = (uint8_t)(word >> 16);
	data[3] = (uint8_t)(word >> 24);
}

/* SEND uses separate ID and DLC words; RECV reserves word 0 for status. */
static inline void can_pack_send(ulmk_msg_t *msg, const can_frame_t *frame)
{
	msg->label = CAN_MSG_SEND;
	msg->words[0] = frame->id;
	msg->words[1] = frame->dlc;
	msg->words[2] = can_pack_word(frame->data);
	msg->words[3] = can_pack_word(frame->data + 4);
}

static inline int can_unpack_send(const ulmk_msg_t *msg, can_frame_t *frame)
{
	if (msg->words[0] > 0x7ffu || msg->words[1] > sizeof(frame->data)) {
		return ULMK_EINVAL;
	}
	frame->id = msg->words[0];
	frame->dlc = (uint8_t)msg->words[1];
	can_unpack_word(msg->words[2], frame->data);
	can_unpack_word(msg->words[3], frame->data + 4);
	return ULMK_OK;
}

static inline void can_pack_recv(ulmk_msg_t *reply, const can_frame_t *frame)
{
	reply->words[1] = frame->id | ((uint32_t)frame->dlc << 16);
	reply->words[2] = can_pack_word(frame->data);
	reply->words[3] = can_pack_word(frame->data + 4);
}

static inline void can_unpack_recv(const ulmk_msg_t *reply, can_frame_t *frame)
{
	frame->id = reply->words[1] & 0x1FFFu;
	frame->dlc = (uint8_t)((reply->words[1] >> 16) & 0xFu);
	can_unpack_word(reply->words[2], frame->data);
	can_unpack_word(reply->words[3], frame->data + 4);
}

#endif /* CAN_INTERNAL_H */
