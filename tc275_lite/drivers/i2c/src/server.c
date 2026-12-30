/* SPDX-License-Identifier: MIT */
#include <i2c/_server.h>
#include "i2c_internal.h"

ulmk_tid_t i2c_init(uint8_t n, uint32_t bitrate_hz)
{
	ulmk_thread_attr_t attr = {
		.priority = 3u, .stack_size = 1536u,
		.resource_mask = ULMK_BOARD_RESOURCE(I2C0),
	};

	/* FDIV is set under EndInit before userspace starts. */
	if (n || (bitrate_hz && bitrate_hz != ULMK_BOARD_I2C0_BITRATE_HZ)) {
		return ULMK_TID_INVALID;
	}
	return i2c_spawn(&attr, n, ULMK_BOARD_I2C0_BITRATE_HZ,
			 ULMK_BOARD_IRQ_I2C0_P, ULMK_BOARD_SRC_I2C0_P,
			 I2C_XFER_MAX);
}
