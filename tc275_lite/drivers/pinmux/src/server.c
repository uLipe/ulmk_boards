/* SPDX-License-Identifier: MIT */
#include <pinmux/_hardware.h>

ulmk_tid_t pinmux_init(uint8_t n)
{
	return pinmux_spawn(n, 2u, 1024u);
}
