/* SPDX-License-Identifier: MIT */
#ifndef UL_GPIO_HARDWARE_H
#define UL_GPIO_HARDWARE_H

#include <stdint.h>

int gpio_write_level(uint16_t enc, int value);
int gpio_read_level(uint16_t enc, int *value);

#endif
