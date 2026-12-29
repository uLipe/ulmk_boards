/* SPDX-License-Identifier: MIT */
#include <ulmk/microkernel.h>
#include <stdint.h>
#include <stddef.h>
#include "i2c_internal.h"

static int i2c_call(uint8_t n, uint32_t label, uint8_t addr7,
		    const uint8_t *tx, uint8_t *rx, size_t len)
{
	ulmk_msg_t msg;
	int rc;

	rc = i2c_pack_request(&msg, label, addr7, tx, len);
	if (rc != ULMK_OK) {
		return rc;
	}
	if (n >= I2C_MAX || g_i2c_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	rc = ulmk_ep_call(g_i2c_eps[n], &msg);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = (int)(int32_t)msg.words[0];
	if (rc > 0 && rx) {
		if ((size_t)rc > len) {
			return ULMK_EINVAL;
		}
		i2c_unpack_bytes(&msg.words[1], rx, (size_t)rc);
	}
	return rc;
}

int i2c_write(uint8_t n, uint8_t addr7, const uint8_t *data, size_t len)
{
	return i2c_call(n, I2C_MSG_WRITE, addr7, data, NULL, len);
}

int i2c_read(uint8_t n, uint8_t addr7, uint8_t *data, size_t len)
{
	return i2c_call(n, I2C_MSG_READ, addr7, NULL, data, len);
}

int i2c_writeread(uint8_t n, uint8_t addr7,
		  const uint8_t *w, size_t wlen, uint8_t *r, size_t rlen)
{
	int rc;

	rc = i2c_write(n, addr7, w, wlen);
	if (rc < 0) {
		return rc;
	}
	return i2c_read(n, addr7, r, rlen);
}

int i2c_probe(uint8_t n, uint8_t addr7)
{
	return i2c_write(n, addr7, NULL, 0u);
}
