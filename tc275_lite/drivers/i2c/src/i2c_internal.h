/* SPDX-License-Identifier: MIT */
#ifndef I2C_INTERNAL_H
#define I2C_INTERNAL_H

#include <i2c.h>
#include <i2c/_protocol.h>

#define I2C_XFER_MAX	I2C_COUNT_MAX

_Static_assert(I2C_MAX == I2C_CONTROLLERS, "check I2C controller count");

/* Preserve the BSP's byte-count return convention for legacy callers. */
static inline int i2c_unpack_count(const ulmk_msg_t *reply, uint8_t *rx, size_t len)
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

#endif
