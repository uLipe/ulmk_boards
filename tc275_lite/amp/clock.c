/* SPDX-License-Identifier: MIT */
#include <IfxStm_reg.h>
#include <ulmk/platform.h>
#include "tc275_amp.h"
#include "_clock.h"

_Static_assert(ULMK_DT_AMP_TIME_BASE == (uintptr_t)&MODULE_STM2.TIM0,
	       "AMP clock must begin at STM2 TIM0");

int tc275_amp_clock_open(bool pace)
{
	uint32_t perms = ULMK_PERM_READ;

	if (pace) {
#ifdef ULMK_TRICORE_BOOT_CPU
		return AMP_DENIED;
#else
		perms |= ULMK_PERM_WRITE;
#endif
	}
	return ulmk_mem_map_resource(ULMK_RESOURCE_ID_AMP_TIME, perms) ? AMP_OK : AMP_DENIED;
}

uint32_t tc275_amp_ticks(void)
{
	return MODULE_STM2.TIM0.U;
}

#ifndef ULMK_TRICORE_BOOT_CPU
_Static_assert(ULMK_DT_AMP_TIME_SIZE == 0x38u, "host must map TIM0 through ISCR");

uint32_t tc275_amp_now_ms(void)
{
	uint32_t hi;
	uint32_t lo;
	uint64_t ticks;

	/* TIM0 alone wraps in 43 seconds. CAP is shared with other readers. */
	do {
		hi = MODULE_STM2.TIM6.U;
		lo = MODULE_STM2.TIM0.U;
	} while (hi != MODULE_STM2.TIM6.U);
	ticks = ((uint64_t)hi << 32) | lo;
	return (uint32_t)(ticks / (ULMK_BOARD_FSTM_HZ / 1000u));
}

int tc275_amp_pace_start(ulmk_notif_t events)
{
	MODULE_STM2.ICR.U = 0u;
	MODULE_STM2.ISCR.U = 1u;
	MODULE_STM2.CMCON.U = 0x1fu;
	if (ulmk_irq_bind_hw(TC275_PACE_IRQ, events, TC275_PACE_BIT,
			     ULMK_BOARD_SRC_STM2_SR0) != ULMK_OK ||
	    ulmk_irq_enable(TC275_PACE_IRQ) != ULMK_OK) {
		return AMP_IO;
	}
	return AMP_OK;
}

int tc275_amp_pace_wait(ulmk_notif_t events, uint32_t target)
{
	uint32_t bits;
	int rc;

	/* Leave 5 us to program the compare without racing the match. */
	if ((int32_t)(target - tc275_amp_ticks()) < (int32_t)(ULMK_BOARD_FSTM_HZ / 200000u)) {
		return AMP_TIMEOUT;
	}
	MODULE_STM2.CMP[0].U = target;
	MODULE_STM2.ICR.U = 1u;
	rc = ulmk_notif_wait_timeout(events, 1u << TC275_PACE_BIT, &bits, 1000u);
	MODULE_STM2.ICR.U = 0u;
	MODULE_STM2.ISCR.U = 1u;
	__asm__ volatile("dsync" ::: "memory");
	if (rc != ULMK_OK || bits != (1u << TC275_PACE_BIT)) {
		return rc == ULMK_ETIMEOUT ? AMP_TIMEOUT : AMP_IO;
	}
	return ulmk_irq_ack(TC275_PACE_IRQ) == ULMK_OK ? AMP_OK : AMP_IO;
}

int tc275_amp_pace_stop(void)
{
	return ulmk_irq_disable(TC275_PACE_IRQ) == ULMK_OK ? AMP_OK : AMP_IO;
}
#endif
