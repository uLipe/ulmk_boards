/* SPDX-License-Identifier: MIT */
/* Private pre-relocation SCU access. Use the TC27D SFR map exclusively. */

#ifndef BOARD_REGS_H
#define BOARD_REGS_H

#include <stdint.h>
#include "IfxScu_reg.h"
#include "IfxScu_bf.h"

#define SCU_SETTLE_LIMIT	10000u

enum boot_fault {
	BOOT_ENDINIT = 1,
	BOOT_WDT,
	BOOT_CCU0,
	BOOT_CCU1,
	BOOT_XTAL,
	BOOT_K2,
	BOOT_VCO,
	BOOT_FLASH,
	BOOT_STM0,
	BOOT_STM1,
	BOOT_STM2,
	BOOT_CPU_HALT,
};

/* The CPU0 call pulls the strong EndInit hooks from the BSP archive on UP. */
__attribute__((visibility("hidden")))
void tc275_wdt_disable_cpu(Ifx_SCU_WDTCPU *wdt);

/* No runtime or console yet. Keep the reason on this core's stack for OCDS. */
static __attribute__((noreturn, noinline)) void boot_stop(volatile enum boot_fault reason)
{
	for (;;) {
		(void)reason;
	}
}

#define WAIT_FOR(ready, limit, timeout) do {			\
	uint32_t remaining = (limit);				\
	while (!(ready)) {					\
		if (--remaining == 0u) {				\
			timeout;				\
		}						\
	}							\
} while (0)

/*
 * IfxScuWdt_*EndinitInline waits forever on readback. Keep its password
 * helpers and two full-word writes, but bound the handshake. CPU and Safety
 * CON0 have identical fields on TC27D. No MMIO bitfield RMW here.
 */
static void change_endinit(volatile unsigned int *con0, uint16_t pw, uint32_t set)
{
	Ifx_SCU_WDTCPU_CON0 value;

	value.U = *con0;
	value.B.PW = pw;
	if (value.B.LCK) {
		value.B.ENDINIT = 1u;
		value.B.LCK = 0u;
		*con0 = value.U;
		value.B.REL = *con0 >> IFX_SCU_WDTCPU_CON0_REL_OFF;
	}
	value.B.ENDINIT = set;
	value.B.LCK = 1u;
	*con0 = value.U;
	WAIT_FOR((*con0 & IFX_SCU_WDTCPU_CON0_ENDINIT_MSK) == set,
		 SCU_SETTLE_LIMIT, boot_stop(BOOT_ENDINIT));
}

static inline void cpu_endinit(Ifx_SCU_WDTCPU *wdt, uint16_t pw, uint32_t set)
{
	change_endinit(&wdt->CON0.U, pw, set);
}

static inline void safety_endinit(uint16_t pw, uint32_t set)
{
	change_endinit(&MODULE_SCU.WDTS.CON0.U, pw, set);
}

#endif /* BOARD_REGS_H */
