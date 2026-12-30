/* SPDX-License-Identifier: MIT */
#ifndef UL_I2C_PROTOCOL_H
#define UL_I2C_PROTOCOL_H

#include <i2c.h>

#define I2C_MSG_WRITE		1u
#define I2C_MSG_READ		2u
#define I2C_MSG_WRITEREAD	3u

extern ulmk_ep_t g_i2c_eps[I2C_MAX];

_Static_assert(I2C_XFER_MAX <= (ULMK_MSG_WORDS - 2u) * sizeof(uint32_t),
	       "I2C transfer exceeds IPC payload");

struct i2c_request {
	uint8_t addr7;
	uint8_t wlen;
	uint8_t rlen;
	uint8_t data[I2C_XFER_MAX];
};

static inline void i2c_pack_status(ulmk_msg_t *reply, int status)
{
	*reply = (ulmk_msg_t){ .words = { (uint32_t)status } };
}

static inline int i2c_status(const ulmk_msg_t *msg)
{
	return (int32_t)msg->words[0];
}

#endif
