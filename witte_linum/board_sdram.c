/* SPDX-License-Identifier: MIT */
/*
 * Userspace R/W check after a successful boot probe and SDRAM mapping.
 */
#include <stdint.h>
#include "board_sdram.h"
#include "board_config.h"

#define SDRAM_MAGIC_A	0xA5A55A5Au
#define SDRAM_MAGIC_B	0x5A5AA5A5u

int board_sdram_probe(void)
{
	volatile uint32_t *p;
	uint32_t v0;
	uint32_t v1;

	p = (volatile uint32_t *)(uintptr_t)ULMK_BOARD_SDRAM_BASE;
	p[0] = SDRAM_MAGIC_A;
	p[1] = SDRAM_MAGIC_B;
	__asm__ volatile("dsb" ::: "memory");
	v0 = p[0];
	v1 = p[1];
	if (v0 != SDRAM_MAGIC_A || v1 != SDRAM_MAGIC_B)
		return -1;
	return 0;
}

int board_sdram_ready(void)
{
	return board_sdram_probe() == 0;
}
