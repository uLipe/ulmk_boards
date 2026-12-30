/* SPDX-License-Identifier: MIT */
#include "i2c_internal.h"

int i2c_write(uint8_t n, uint8_t addr7, const uint8_t *data, size_t len)
{
	int rc = i2c_bsp_call(n, I2C_XFER_MAX, addr7, data, len, NULL, 0u);

	return rc == ULMK_OK ? (int)len : rc;
}

int i2c_read(uint8_t n, uint8_t addr7, uint8_t *data, size_t len)
{
	int rc;

	if (!len || !data) {
		return ULMK_EINVAL;
	}
	rc = i2c_bsp_call(n, I2C_XFER_MAX, addr7, NULL, 0u, data, len);
	return rc == ULMK_OK ? (int)len : rc;
}

int i2c_writeread(uint8_t n, uint8_t addr7,
		  const uint8_t *w, size_t wlen, uint8_t *r, size_t rlen)
{
	int rc;

	if (!r || !rlen || rlen > I2C_XFER_MAX) {
		return ULMK_EINVAL;
	}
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
