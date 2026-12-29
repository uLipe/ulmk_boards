/* SPDX-License-Identifier: MIT */
#ifndef I2C_INTERNAL_H
#define I2C_INTERNAL_H

#include <ulmk/microkernel.h>
#include <i2c.h>
#include "drivers/_ipc_bytes.h"

#define I2C_MSG_WRITE		1u
#define I2C_MSG_READ		2u
#define I2C_MSG_WRITEREAD	3u
#define I2C_MSG_PROBE		4u

#define I2C_XFER_MAX		16u
#define I2C_WRITEREAD_MAX_TX	4u
#define I2C_NOTIF_EV		0u

extern ulmk_ep_t g_i2c_eps[I2C_MAX];

_Static_assert(I2C_XFER_MAX <= (ULMK_MSG_WORDS - 2u) * sizeof(uint32_t),
	       "I2C transfer exceeds IPC payload");

struct i2c_request {
	uint8_t addr7;
	uint8_t wlen;
	uint8_t rlen;
	uint8_t data[I2C_XFER_MAX];
};

/* Both directions use words 2..5. A NULL write buffer clocks out zeros. */
static inline void i2c_pack_request(ulmk_msg_t *msg, uint32_t label,
				    uint8_t addr7, const uint8_t *w,
				    size_t wlen, size_t rlen)
{
	*msg = (ulmk_msg_t){ .label = label, .words = { addr7 & 0x7Fu } };
	if (label == I2C_MSG_WRITEREAD) {
		msg->words[1] = (uint32_t)wlen | ((uint32_t)rlen << 8);
	} else {
		msg->words[1] = (uint32_t)(wlen + rlen);
	}
	if (w) {
		ipc_pack_bytes(&msg->words[2], w, wlen);
	}
}

static inline int i2c_unpack_request(const ulmk_msg_t *msg,
				     struct i2c_request *req)
{
	uint32_t len = msg->words[1];

	req->addr7 = (uint8_t)(msg->words[0] & 0x7Fu);
	req->wlen = 0u;
	req->rlen = 0u;
	switch (msg->label) {
	case I2C_MSG_PROBE:
		return ULMK_OK;
	case I2C_MSG_WRITE:
		if (len > I2C_XFER_MAX) {
			return ULMK_EINVAL;
		}
		req->wlen = (uint8_t)len;
		break;
	case I2C_MSG_READ:
		if (!len || len > I2C_XFER_MAX) {
			return ULMK_EINVAL;
		}
		req->rlen = (uint8_t)len;
		return ULMK_OK;
	case I2C_MSG_WRITEREAD:
		req->wlen = (uint8_t)len;
		req->rlen = (uint8_t)(len >> 8);
		if (!req->wlen || req->wlen > I2C_WRITEREAD_MAX_TX ||
		    !req->rlen || req->rlen > I2C_XFER_MAX) {
			return ULMK_EINVAL;
		}
		break;
	default:
		return ULMK_EINVAL;
	}
	ipc_unpack_bytes(&msg->words[2], req->data, req->wlen);
	return ULMK_OK;
}

static inline void i2c_pack_reply(ulmk_msg_t *reply, int rc,
				  const struct i2c_request *req)
{
	*reply = (ulmk_msg_t){ .words = { (uint32_t)rc } };
	if (rc == ULMK_OK) {
		ipc_pack_bytes(&reply->words[2], req->data, req->rlen);
	}
}

#endif /* I2C_INTERNAL_H */
