/* SPDX-License-Identifier: MIT */
/*
 * Driver-context R/W check after mapping, before the framebuffer is in use.
 */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "board_sdram.h"

#define SDRAM_MAGIC_A	0xA5A55A5Au
#define SDRAM_MAGIC_B	0x5A5AA5A5u

int board_sdram_probe(void)
{
	volatile uint32_t *p = (volatile uint32_t *)ULMK_BOARD_SDRAM_BASE;
	const void *base = (const void *)ULMK_BOARD_SDRAM_BASE;
	uint32_t v0;
	uint32_t v1;
	int rc;
	int restore;

	v0 = p[0];
	v1 = p[1];
	/* Invert the boot pattern. A DSB alone may only read back dirty cache. */
	p[0] = SDRAM_MAGIC_B;
	p[1] = SDRAM_MAGIC_A;
	rc = ulmk_dcache_clean_invalidate(base, 2u * sizeof(*p));
	if (rc == ULMK_OK && (p[0] != SDRAM_MAGIC_B || p[1] != SDRAM_MAGIC_A)) {
		rc = ULMK_EINVAL;
	}
	p[0] = v0;
	p[1] = v1;
	restore = ulmk_dcache_clean_invalidate(base, 2u * sizeof(*p));
	return rc == ULMK_OK ? restore : rc;
}

int board_sdram_ready(void)
{
	return board_sdram_probe() == 0;
}
