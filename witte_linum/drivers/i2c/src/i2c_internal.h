/* SPDX-License-Identifier: MIT */
#ifndef I2C_INTERNAL_H
#define I2C_INTERNAL_H

#define I2C_MSG_PROBE		4u
#define I2C_XFER_MAX		16u
#define I2C_WRITEREAD_MAX_TX	4u

#include "../../../../common/i2c/_protocol.h"
#include "drivers/_ipc_bytes.h"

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

	if (msg->words[0] > 0x7fu || len > UINT16_MAX) {
		return ULMK_EINVAL;
	}
	req->addr7 = (uint8_t)msg->words[0];
	req->wlen = 0u;
	req->rlen = 0u;
	switch (msg->label) {
	case I2C_MSG_PROBE:
		return len ? ULMK_EINVAL : ULMK_OK;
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
	i2c_pack_status(reply, rc);
	if (rc == ULMK_OK) {
		ipc_pack_bytes(&reply->words[2], req->data, req->rlen);
	}
}

static inline int i2c_unpack_reply(const ulmk_msg_t *reply, uint8_t *rx, size_t len)
{
	int rc = i2c_status(reply);

	if (rc == ULMK_OK && rx) {
		ipc_unpack_bytes(&reply->words[2], rx, len);
	}
	return rc;
}

#endif /* I2C_INTERNAL_H */
