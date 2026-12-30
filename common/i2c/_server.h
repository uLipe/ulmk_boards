/* SPDX-License-Identifier: MIT */
#ifndef UL_I2C_SERVER_H
#define UL_I2C_SERVER_H

#include <ulmk/microkernel.h>

ulmk_tid_t i2c_spawn(ulmk_thread_attr_t *attr, uint8_t n, uint32_t bitrate_hz,
		      uint8_t irq, uintptr_t src);

#endif
