/* SPDX-License-Identifier: MIT */
#ifndef UL_TOUCH_HARDWARE_H
#define UL_TOUCH_HARDWARE_H

#include <stdbool.h>
#include <stdint.h>
#include <ulmk/microkernel.h>

#define TOUCH_NOTIF_EXTI	0u

struct touch_hw {
	ulmk_notif_t notif;
	void *int_gpio;
};

int touch_hw_init(void *ctx);
int touch_hw_wait(void *ctx, uint32_t timeout_ms);
/* Return 1 with coordinates, 0 without a contact, or an I2C error. */
int touch_hw_sample(void *ctx, bool poll, uint16_t *x, uint16_t *y);

#endif
