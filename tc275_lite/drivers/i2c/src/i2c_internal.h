/* SPDX-License-Identifier: MIT */
#ifndef I2C_INTERNAL_H
#define I2C_INTERNAL_H

#define I2C_XFER_MAX		8u

#include "../../../../common/i2c/_protocol.h"

/* Requests start at word 2, replies at word 1 after the signed count. */
static inline void i2c_pack_bytes(uint32_t *words, const uint8_t *data,
				  size_t len)
{
	size_t i;

	for (i = 0u; i < len; i++) {
		words[i / 4u] |= (uint32_t)data[i] << ((i % 4u) * 8u);
	}
}

static inline void i2c_unpack_bytes(const uint32_t *words, uint8_t *data,
				    size_t len)
{
	size_t i;

	for (i = 0u; i < len; i++) {
		data[i] = (uint8_t)(words[i / 4u] >> ((i % 4u) * 8u));
	}
}

static inline int i2c_pack_request(ulmk_msg_t *msg, uint32_t label,
				   uint8_t addr7, const uint8_t *data, size_t len)
{
	if (len > I2C_XFER_MAX) {
		return ULMK_EINVAL;
	}
	*msg = (ulmk_msg_t){ .label = label, .words = { addr7 & 0x7Fu, len } };
	if (data) {
		i2c_pack_bytes(&msg->words[2], data, len);
	}
	return ULMK_OK;
}

static inline int i2c_unpack_request(const ulmk_msg_t *msg,
				     struct i2c_request *req)
{
	uint32_t len = msg->words[1];

	if (msg->words[0] > 0x7fu || len > I2C_XFER_MAX) {
		return ULMK_EINVAL;
	}
	req->addr7 = msg->words[0];
	req->rlen = 0u;
	req->wlen = 0u;
	if (msg->label == I2C_MSG_WRITE) {
		req->wlen = len;
		i2c_unpack_bytes(&msg->words[2], req->data, len);
	} else if (msg->label == I2C_MSG_READ && len) {
		req->rlen = len;
	} else {
		return ULMK_EINVAL;
	}
	return ULMK_OK;
}

static inline void i2c_pack_reply(ulmk_msg_t *reply, int rc,
				  const struct i2c_request *req)
{
	i2c_pack_status(reply, rc);
	if (rc == ULMK_OK) {
		reply->words[0] = req->rlen + req->wlen;
		i2c_pack_bytes(&reply->words[1], req->data, req->rlen);
	}
}

static inline int i2c_unpack_reply(const ulmk_msg_t *reply, uint8_t *rx, size_t len)
{
	int rc = i2c_status(reply);

	if (rc > 0 && rx) {
		if ((size_t)rc > len) {
			return ULMK_EINVAL;
		}
		i2c_unpack_bytes(&reply->words[1], rx, (size_t)rc);
	}
	return rc;
}

#endif /* I2C_INTERNAL_H */
