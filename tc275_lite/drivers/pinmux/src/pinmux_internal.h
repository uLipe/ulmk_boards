/* SPDX-License-Identifier: MIT */
#ifndef PINMUX_INTERNAL_H
#define PINMUX_INTERNAL_H

#include <ulmk/microkernel.h>
#include <pinmux.h>

#define PINMUX_MSG_CONFIG	1u
#define PINMUX_MSG_SET		2u
#define PINMUX_MSG_GET		3u

extern ulmk_ep_t g_pinmux_eps[];

/* Internal IPC for the GPIO and CAN servers. */
int pinmux_set(uint16_t pin, int value);
int pinmux_get(uint16_t pin, int *value);

#endif /* PINMUX_INTERNAL_H */
