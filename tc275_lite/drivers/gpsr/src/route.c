/* SPDX-License-Identifier: MIT */
#include <stdbool.h>
#include <stdint.h>
#include "_route.h"

#define SRC_SRE		(1u << 10)
#define SRC_TOS_CPU2	(2u << 11)
#define SRC_CLRR	(1u << 25)
#define SRC_SETR	(1u << 26)
#define SRC_ROUTE	0x1cffu

/* Supervisor only. Neither endpoint accepts a register or mask from IPC. */
void ulmk_board_irq_kick(void)
{
	volatile uint32_t *src = (volatile uint32_t *)GPSR_TX;

	__asm__ volatile("dsync" ::: "memory");
	*src |= SRC_SETR;
	__asm__ volatile("dsync" ::: "memory");
}

#ifndef ULMK_TRICORE_BOOT_CPU
/* CPU2 is still held at reset. Each ulmk enables its own RX after bind. */
bool gpsr_route_prepare(bool bare_cpu2)
{
	volatile uint32_t *host = (volatile uint32_t *)GPSR01;
	volatile uint32_t *remote = (volatile uint32_t *)GPSR21;
	uint32_t rx = ULMK_BOARD_IRQ_KICK_RX;
	uint32_t tx = rx | SRC_TOS_CPU2 | (bare_cpu2 ? SRC_SRE : 0u);

	if ((*host | *remote) & SRC_SRE) {
		return false;
	}
	*host = (*host & ~SRC_ROUTE) | rx | SRC_CLRR;
	*remote = (*remote & ~SRC_ROUTE) | tx | SRC_CLRR;
	__asm__ volatile("dsync" ::: "memory");
	return (*host & SRC_ROUTE) == rx && (*remote & SRC_ROUTE) == tx;
}
#endif
