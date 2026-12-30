/* SPDX-License-Identifier: MIT */
#include <stdbool.h>
#include <stdint.h>
#include <gpsr_route.h>
#include "Src/Std/IfxSrc.h"

_Static_assert(GPSR01 == (uintptr_t)&SRC_GPSR01 &&
	       GPSR21 == (uintptr_t)&SRC_GPSR21, "DTS / TC27D SRC mismatch");

/* Supervisor only. Neither endpoint accepts a register or mask from IPC. */
void ulmk_board_irq_kick(void)
{
	__asm__ volatile("dsync" ::: "memory");
	IfxSrc_setRequest((volatile Ifx_SRC_SRCR *)GPSR_TX);
	__asm__ volatile("dsync" ::: "memory");
}

#ifndef ULMK_TRICORE_BOOT_CPU
static bool route_matches(Ifx_SRC_SRCR src, IfxSrc_Tos cpu, bool enable)
{
	return src.B.SRPN == ULMK_BOARD_IRQ_KICK_RX && src.B.TOS == cpu &&
	       src.B.SRE == enable;
}

/* CPU2 is still held at reset. Each ulmk enables its own RX after bind. */
bool gpsr_route_prepare(bool bare_cpu2)
{
	Ifx_SRC_SRCR host;
	Ifx_SRC_SRCR remote;

	if (SRC_GPSR01.B.SRE | SRC_GPSR21.B.SRE) {
		return false;
	}
	/* IfxSrc_init uses separate writes. Commit routing and CLRR together. */
	host.U = SRC_GPSR01.U;
	host.B.SRPN = ULMK_BOARD_IRQ_KICK_RX;
	host.B.TOS = IfxSrc_Tos_cpu0;
	host.B.SRE = 0;
	host.B.CLRR = 1;
	SRC_GPSR01.U = host.U;
	remote.U = SRC_GPSR21.U;
	remote.B.SRPN = ULMK_BOARD_IRQ_KICK_RX;
	remote.B.TOS = IfxSrc_Tos_cpu2;
	remote.B.SRE = bare_cpu2;
	remote.B.CLRR = 1;
	SRC_GPSR21.U = remote.U;
	__asm__ volatile("dsync" ::: "memory");
	return route_matches(SRC_GPSR01, IfxSrc_Tos_cpu0, false) &&
	       route_matches(SRC_GPSR21, IfxSrc_Tos_cpu2, bare_cpu2);
}
#endif
