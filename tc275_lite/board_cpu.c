/* SPDX-License-Identifier: MIT */
/* CPU-local watchdog and EndInit, independent of the primary boot sequence. */

#include <stdint.h>

#include "Ifx_Cfg.h"
#include "Cpu/Std/IfxCpu.h"
#include "Scu/Std/IfxScuWdt.h"
#include "board_regs.h"
#include "board_smp.h"

/* Unlocking another core's WDTCPU never completes the EndInit handshake. */
static Ifx_SCU_WDTCPU *local_wdt(void)
{
	uint32_t id = IfxCpu_getCoreIndex();

	/* AMP CPU2 can be outside the host's configured SMP CPU count. */
	if (id > 2u) {
		boot_stop(BOOT_WDT);
	}
	return &MODULE_SCU.WDTCPU[id];
}

void tc275_wdt_disable_cpu(Ifx_SCU_WDTCPU *wdt)
{
	uint16_t pw;

	pw = IfxScuWdt_getCpuWatchdogPasswordInline(wdt);
	cpu_endinit(wdt, pw, 0u);
	wdt->CON1.B.DR = 1u;
	cpu_endinit(wdt, pw, 1u);
	WAIT_FOR(wdt->CON1.B.DR, SCU_SETTLE_LIMIT, boot_stop(BOOT_WDT));
}

void ulmk_board_cpu_endinit_clear(void)
{
	Ifx_SCU_WDTCPU *wdt = local_wdt();

	cpu_endinit(wdt, IfxScuWdt_getCpuWatchdogPasswordInline(wdt), 0u);
}

void ulmk_board_cpu_endinit_set(void)
{
	Ifx_SCU_WDTCPU *wdt = local_wdt();

	cpu_endinit(wdt, IfxScuWdt_getCpuWatchdogPasswordInline(wdt), 1u);
}

void ulmk_board_cpu_wdt_disable_self(void)
{
	Ifx_SCU_WDTCPU *wdt = local_wdt();

	/* OCDS may already have disarmed this core's watchdog. */
	if (!wdt->CON1.B.DR) {
		tc275_wdt_disable_cpu(wdt);
	}
}
