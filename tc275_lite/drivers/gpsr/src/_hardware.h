/* SPDX-License-Identifier: MIT */
#ifndef UL_GPSR_HARDWARE_H
#define UL_GPSR_HARDWARE_H

#include <ulmk/microkernel.h>
#include <gpsr_route.h>

static inline int gpsr_hw_bind(ulmk_notif_t irq)
{
	return ulmk_irq_bind_hw(ULMK_BOARD_IRQ_KICK_RX, irq, 0u,
				ULMK_BOARD_IRQ_KICK_SRC);
}

static inline int gpsr_hw_enable(void)
{
	return ulmk_irq_enable(ULMK_BOARD_IRQ_KICK_RX);
}

static inline int gpsr_hw_disable(void)
{
	return ulmk_irq_disable(ULMK_BOARD_IRQ_KICK_RX);
}

static inline int gpsr_hw_ack(void)
{
	return ulmk_irq_ack(ULMK_BOARD_IRQ_KICK_RX);
}

static inline int gpsr_hw_kick(void)
{
	uint32_t ret;

	ULMK_SYSCALL_0(ULMK_BOARD_IRQ_KICK_TIN, ret);
	return (int32_t)ret;
}

#endif
