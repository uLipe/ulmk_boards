/* SPDX-License-Identifier: MIT */
#ifndef UL_TOUCH_HARDWARE_H
#define UL_TOUCH_HARDWARE_H

#include <stdint.h>
#include <ulmk/microkernel.h>

#define TOUCH_NOTIF_EXTI	0u

int touch_hw_init(void);
int touch_hw_wait(ulmk_notif_t notif, uint32_t timeout_ms);
/* Return 1 with coordinates, 0 without a contact, or an I2C error. */
int touch_hw_sample(uint16_t *x, uint16_t *y, int check_pin);

#endif
