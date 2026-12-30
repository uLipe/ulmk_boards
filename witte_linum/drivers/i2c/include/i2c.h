/* SPDX-License-Identifier: MIT */
#ifndef I2C_H
#define I2C_H

#include <ulmk/microkernel.h>
#include <stdint.h>
#include <stddef.h>
#include "board_config.h"

#define I2C_MAX	ULMK_BOARD_I2C_MAX

/*
 * Root starts pinmux before i2c_init, which also starts DMA. I2C3 supports
 * standard and fast mode (100000 or 400000 Hz; 0 selects fast mode).
 * Up to 16 bytes per transfer; ULMK_OK on success, ULMK_ESRCH for NACK.
 * Per phase: 10 ms DMA wait, then up to 5 ms for STOP.
 */
ulmk_tid_t i2c_init(uint8_t n, uint32_t bitrate_hz);
int i2c_write(uint8_t n, uint8_t addr7, const uint8_t *data, size_t len);
int i2c_read(uint8_t n, uint8_t addr7, uint8_t *data, size_t len);
/* One IPC, write 1..4 bytes, STOP, read 1..16 bytes. No repeated START. */
int i2c_writeread(uint8_t n, uint8_t addr7,
		  const uint8_t *w, size_t wlen, uint8_t *r, size_t rlen);
int i2c_probe(uint8_t n, uint8_t addr7);

#endif /* I2C_H */
