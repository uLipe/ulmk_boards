/* SPDX-License-Identifier: MIT */
#include <dma.h>
#include <i2c/_server.h>
#include "i2c_internal.h"

_Static_assert(I2C_XFER_MAX <= DMA_XFER_MAX, "I2C phase exceeds DMA capacity");

ulmk_tid_t i2c_init(uint8_t n, uint32_t bitrate_hz)
{
	ulmk_thread_attr_t attr = {
		.priority = 2u, .stack_size = 2048u,
		.resource_mask = ULMK_BOARD_RESOURCE(I2C3),
	};

	if (!bitrate_hz) {
		bitrate_hz = ULMK_BOARD_I2C_BITRATE_HZ;
	}
	if (n || (bitrate_hz != 100000u && bitrate_hz != 400000u) ||
	    dma_init() == ULMK_TID_INVALID) {
		return ULMK_TID_INVALID;
	}
	return i2c_spawn(&attr, n, bitrate_hz, ULMK_BOARD_IRQ_I2C3_EV,
			 ULMK_BOARD_NVIC_SRC(ULMK_BOARD_NVIC_I2C3_EV),
			 I2C_XFER_MAX);
}
