/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <stddef.h>
#include <ulmk/microkernel.h>
#include "i2c_internal.h"

static int i2c_call(uint8_t n, ulmk_msg_t *msg, uint8_t *rx, size_t len)
{
	int ret;

	if (n >= I2C_MAX || g_i2c_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	ret = ulmk_ep_call(g_i2c_eps[n], msg);
	if (ret != ULMK_OK) {
		return ret;
	}
	ret = (int)(int32_t)msg->words[0];
	if (ret == ULMK_OK && rx) {
		ipc_unpack_bytes(&msg->words[2], rx, len);
	}
	return ret;
}

int i2c_write(uint8_t n, uint8_t addr7, const uint8_t *data, size_t len)
{
	ulmk_msg_t msg;

	if (len > I2C_XFER_MAX) {
		return ULMK_EINVAL;
	}
	i2c_pack_request(&msg, I2C_MSG_WRITE, addr7, data, len, 0u);
	return i2c_call(n, &msg, NULL, 0u);
}

int i2c_read(uint8_t n, uint8_t addr7, uint8_t *data, size_t len)
{
	ulmk_msg_t msg;

	if (!data || len > I2C_XFER_MAX) {
		return ULMK_EINVAL;
	}
	i2c_pack_request(&msg, I2C_MSG_READ, addr7, NULL, 0u, len);
	return i2c_call(n, &msg, data, len);
}

int i2c_writeread(uint8_t n, uint8_t addr7,
		  const uint8_t *w, size_t wlen, uint8_t *r, size_t rlen)
{
	ulmk_msg_t msg;

	if ((!w && wlen) || (!r && rlen) || wlen > I2C_WRITEREAD_MAX_TX ||
	    rlen > I2C_XFER_MAX) {
		return ULMK_EINVAL;
	}
	i2c_pack_request(&msg, I2C_MSG_WRITEREAD, addr7, w, wlen, rlen);
	return i2c_call(n, &msg, r, rlen);
}

int i2c_probe(uint8_t n, uint8_t addr7)
{
	ulmk_msg_t msg;

	i2c_pack_request(&msg, I2C_MSG_PROBE, addr7, NULL, 0u, 0u);
	return i2c_call(n, &msg, NULL, 0u);
}
