/* SPDX-License-Identifier: MIT */
#include "i2c_internal.h"

int i2c_write(uint8_t n, uint8_t addr7, const uint8_t *data, size_t len)
{
	return i2c_bsp_call(n, I2C_XFER_MAX, addr7, data, len, NULL, 0u);
}

int i2c_read(uint8_t n, uint8_t addr7, uint8_t *data, size_t len)
{
	if (!data || !len) {
		return ULMK_EINVAL;
	}
	return i2c_bsp_call(n, I2C_XFER_MAX, addr7, NULL, 0u, data, len);
}

int i2c_writeread(uint8_t n, uint8_t addr7,
		  const uint8_t *w, size_t wlen, uint8_t *r, size_t rlen)
{
	if (!w || !r || !wlen || !rlen || wlen > I2C_WRITEREAD_MAX_TX) {
		return ULMK_EINVAL;
	}
	return i2c_bsp_call(n, I2C_XFER_MAX, addr7, w, wlen, r, rlen);
}

int i2c_probe(uint8_t n, uint8_t addr7)
{
	return i2c_write(n, addr7, NULL, 0u);
}
