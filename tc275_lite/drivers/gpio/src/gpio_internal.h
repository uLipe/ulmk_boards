/* SPDX-License-Identifier: MIT */
#ifndef GPIO_INTERNAL_H
#define GPIO_INTERNAL_H

#include <gpio.h>
#include <gpio/_hardware.h>

extern ulmk_ep_t g_gpio_eps[GPIO_MAX];
extern const struct gpio_irq_ops gpio_eru;

#endif /* GPIO_INTERNAL_H */
