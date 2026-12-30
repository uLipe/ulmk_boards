/* SPDX-License-Identifier: MIT */
#ifndef I2C_H
#define I2C_H

#include <ulmk/microkernel.h>
#include <stdint.h>
#include <stddef.h>
#include "board_config.h"

#define I2C_MAX	ULMK_BOARD_I2C_MAX

/*
 * Root starts pinmux before i2c_init. I2C0 runs at 100 kHz (0 = default).
 * Transfers return a byte count or a negative error; 8 bytes per direction.
 * Each FIFO packet has a 5 ms IRQ wait. A nonempty write first probes the
 * address. Lost arbitration returns ULMK_EPERM, NACK returns ULMK_ESRCH.
 */
ulmk_tid_t i2c_init(uint8_t n, uint32_t bitrate_hz);
int i2c_write(uint8_t n, uint8_t addr7, const uint8_t *data, size_t len);
int i2c_read(uint8_t n, uint8_t addr7, uint8_t *data, size_t len);
/* Two IPC calls with STOP; other callers may interleave. Returns read count. */
int i2c_writeread(uint8_t n, uint8_t addr7,
		  const uint8_t *w, size_t wlen, uint8_t *r, size_t rlen);
/* Address-only write; 0 = ACK, ULMK_ESRCH = NACK (blocks until protocol IRQ). */
int i2c_probe(uint8_t n, uint8_t addr7);

#endif /* I2C_H */
