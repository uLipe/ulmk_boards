/* SPDX-License-Identifier: MIT */
#ifndef UL_I2C_HARDWARE_H
#define UL_I2C_HARDWARE_H

#include <stdbool.h>
#include <stdint.h>
#include <ulmk/microkernel.h>

struct i2c_bus {
	void *controller;
	ulmk_notif_t notif;
	uint32_t bitrate_hz;
	uint8_t irq;
};

int i2c_hw_init(struct i2c_bus *bus);
/* One START to STOP, including address-only probes. Never holds the bus. */
int i2c_hw_phase(struct i2c_bus *bus, uint8_t addr7, uint8_t *data,
		 uint8_t len, bool read);

#endif
