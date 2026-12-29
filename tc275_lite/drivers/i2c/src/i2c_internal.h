/* SPDX-License-Identifier: MIT */
#ifndef I2C_INTERNAL_H
#define I2C_INTERNAL_H

#include <ulmk/microkernel.h>
#include <i2c.h>

#define I2C_MSG_WRITE		1u
#define I2C_MSG_READ		2u
#define I2C_MSG_WRITEREAD	3u
#define I2C_XFER_MAX		8u

extern ulmk_ep_t g_i2c_eps[I2C_MAX];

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

#endif /* I2C_INTERNAL_H */
