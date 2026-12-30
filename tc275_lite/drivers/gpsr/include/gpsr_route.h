/* SPDX-License-Identifier: MIT */
#ifndef UL_GPSR_ROUTE_H
#define UL_GPSR_ROUTE_H

/* BSP contract for the paired supervisor trap, not a userspace MMIO API.
 * Both SDKs supply their own SRC inventory. SR0 stays reserved for SMP. */
#ifndef __ASSEMBLER__
#include <stdbool.h>
#include <ulmk/resources.h>
bool gpsr_route_prepare(bool bare_cpu2);
void ulmk_board_irq_kick(void);
#endif

#define GPSR01			(ULMK_DT_SRC_BASE + 0x1004u)
#define GPSR21			(ULMK_DT_SRC_BASE + 0x1044u)
#define ULMK_BOARD_IRQ_KICK_TIN	ULMK_SYS_IRQ_KICK
#define ULMK_BOARD_IRQ_KICK_RX	10u

#ifdef ULMK_TRICORE_BOOT_CPU
#if ULMK_TRICORE_BOOT_CPU != 2
#error "GPSR21 belongs to CPU2"
#endif
#define ULMK_BOARD_IRQ_KICK_SRC	GPSR21
#define GPSR_TX			GPSR01
#else
#define ULMK_BOARD_IRQ_KICK_SRC	GPSR01
#define GPSR_TX			GPSR21
#endif

#endif
