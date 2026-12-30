/* SPDX-License-Identifier: MIT */
#include <pinmux/_hardware.h>

ulmk_tid_t pinmux_init(uint8_t n)
{
	return pinmux_spawn(n, 1u, 1024u);
}
