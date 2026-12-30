/* SPDX-License-Identifier: MIT */
/*
 * tc275_lite/board_init.c — early hardware bring-up (CPU0 only).
 *
 * Runs from ulmk_kern_start() before .data copy: no globals, no kernel API.
 *
 * Watchdog passwords use Infineon iLLD inlines (TC27D, V1.22.0).
 * PLL / flash follow IfxScuCcu_init() for 20 MHz → 200 MHz without linking
 * IfxScuCcu.c (that file has .data and cannot run pre-relocation).
 */

#include <stdint.h>
#include <ulmk/board.h>

#include "Ifx_Cfg.h"
#include "Cpu/Std/IfxCpu.h"
#include "Scu/Std/IfxScuWdt.h"
#include "IfxAsclin_reg.h"
#include "IfxStm_reg.h"
#include "IfxI2c_reg.h"
#include "IfxVadc_reg.h"
#include "IfxCan_reg.h"
#include "IfxGtm_reg.h"
#include "IfxFlash_reg.h"
#include "_Impl/IfxScu_cfg.h"
#include "board_config.h"
#include "board_regs.h"

_Static_assert(IFX_CFG_SCU_XTAL_FREQUENCY == ULMK_BOARD_FOSC_HZ &&
	       IFX_CFG_SCU_PLL_FREQUENCY == ULMK_BOARD_FCPU_HZ,
	       "iLLD clock profile must match the board");

#ifndef IFXSCUCCU_OSC_STABLECHK_TIME
#define IFXSCUCCU_OSC_STABLECHK_TIME	640
#endif

/* Busy-wait calibrated for ~100 MHz backup / early PLL (EVR / fback). */
static void busy_wait_us(uint32_t us)
{
	volatile uint32_t n = us * 25u;

	while (n-- != 0u) {
	}
}

static void wdt_disable_cpu(Ifx_SCU_WDTCPU *wdt)
{
	uint16_t pw;

	pw = IfxScuWdt_getCpuWatchdogPasswordInline(wdt);
	cpu_endinit(wdt, pw, 0u);
	wdt->CON1.B.DR = 1u;
	cpu_endinit(wdt, pw, 1u);
	WAIT_FOR(wdt->CON1.B.DR, SCU_SETTLE_LIMIT, boot_stop(BOOT_WDT));
}

static void wdt_disable_safety(void)
{
	uint16_t pw;

	pw = IfxScuWdt_getSafetyWatchdogPasswordInline();
	safety_endinit(pw, 0u);
	MODULE_SCU.WDTS.CON1.B.DR = 1u;
	/* Clear double-SMU-reset latch before first service window (UM 7.2.1.10). */
	MODULE_SCU.WDTS.CON1.B.CLRIRF = 1u;
	safety_endinit(pw, 1u);
	WAIT_FOR(MODULE_SCU.WDTS.CON1.B.DR, SCU_SETTLE_LIMIT, boot_stop(BOOT_WDT));
}

/* Caller holds Safety EndInit on entry and on every return. */
static int select_pll_input(void)
{
	WAIT_FOR(!SCU_CCUCON0.B.LCK, SCU_SETTLE_LIMIT, return BOOT_CCU0);
	SCU_CCUCON0.B.CLKSEL = 0u;
	SCU_CCUCON0.B.UP = 1u;
	SCU_PLLCON0.B.SETFINDIS = 1u;

	WAIT_FOR(!SCU_CCUCON1.B.LCK, SCU_SETTLE_LIMIT, return BOOT_CCU1);
	SCU_CCUCON1.B.INSEL = 1u;
	SCU_CCUCON1.B.UP = 1u;

	SCU_OSCCON.B.MODE = 0u;
	SCU_OSCCON.B.OSCVAL = (uint32_t)(IFX_CFG_SCU_XTAL_FREQUENCY / 2500000u) - 1u;
	SCU_OSCCON.B.OSCRES = 1u;

	WAIT_FOR(SCU_OSCCON.B.PLLLV && SCU_OSCCON.B.PLLHV,
		 IFXSCUCCU_OSC_STABLECHK_TIME, return BOOT_XTAL);
	return 0;
}

static int select_pll_clock(void)
{
	Ifx_SCU_CCUCON0 ccucon0;
	Ifx_SCU_CCUCON1 ccucon1;

	WAIT_FOR(SCU_PLLSTAT.B.K2RDY, SCU_SETTLE_LIMIT, return BOOT_K2);
	SCU_PLLCON1.B.K2DIV = 5u; /* (6 - 1) initial */

	SCU_PLLCON0.B.PDIV = 1u;  /* (2 - 1) */
	SCU_PLLCON0.B.NDIV = 59u; /* (60 - 1) */
	SCU_PLLCON0.B.OSCDISCDIS = 1u;
	SCU_PLLCON0.B.PLLPWD = 0u;
	SCU_PLLCON0.B.CLRFINDIS = 1u;
	SCU_PLLCON0.B.PLLPWD = 1u;
	SCU_PLLCON0.B.RESLD = 1u;

	busy_wait_us(50u);

	WAIT_FOR(SCU_PLLSTAT.B.VCOLOCK, SCU_SETTLE_LIMIT, return BOOT_VCO);

	SCU_PLLCON0.B.VCOBYP = 0u;

	WAIT_FOR(!SCU_CCUCON0.B.LCK, SCU_SETTLE_LIMIT, return BOOT_CCU0);
	SCU_CCUCON0.B.CLKSEL = 1u;

	busy_wait_us(200u);

	ccucon0.U = SCU_CCUCON0.U & ~IFXSCU_CFG_CCUCON0_MASK;
	ccucon0.U |= (IFXSCU_CFG_CCUCON0_MASK & IFXSCU_CFG_CCUCON0);
	ccucon0.B.CLKSEL = 1u;
	ccucon0.B.UP = 1u;
	SCU_CCUCON0 = ccucon0;

	WAIT_FOR(!SCU_CCUCON1.B.LCK, SCU_SETTLE_LIMIT, return BOOT_CCU1);
	ccucon1.U = SCU_CCUCON1.U & ~IFXSCU_CFG_CCUCON1_MASK;
	ccucon1.U |= (IFXSCU_CFG_CCUCON1_MASK & IFXSCU_CFG_CCUCON1);
	ccucon1.B.INSEL = 1u;
	ccucon1.B.UP = 1u;
	SCU_CCUCON1 = ccucon1;

	return 0;
}

static int ramp_pll(uint16_t pw_cpu, uint16_t pw_sfty)
{
	Ifx_FLASH_FCON fcon;
	uint32_t k2;

	/* Flash wait states for 200 MHz (CPU EndInit). */
	fcon.U = FLASH0_FCON.U & ~IFXSCU_CFG_FLASH_WAITSTATE_MSK;
	fcon.U |= (IFXSCU_CFG_FLASH_WAITSTATE_MSK & IFXSCU_CFG_FLASH_WAITSTATE_VAL);
	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 0u);
	FLASH0_FCON = fcon;
	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 1u);
	if ((FLASH0_FCON.U ^ fcon.U) & IFXSCU_CFG_FLASH_WAITSTATE_MSK) {
		return BOOT_FLASH;
	}

	/* 600 MHz VCO, K2DIV = divider - 1: 100 → 120 → 150 → 200 MHz. */
	for (k2 = 4u; k2 >= 2u; k2--) {
		WAIT_FOR(SCU_PLLSTAT.B.K2RDY, SCU_SETTLE_LIMIT, return BOOT_K2);
		safety_endinit(pw_sfty, 0u);
		SCU_PLLCON1.B.K2DIV = k2;
		safety_endinit(pw_sfty, 1u);
		busy_wait_us(100u);
	}

	safety_endinit(pw_sfty, 0u);
	SCU_PLLCON0.B.OSCDISCDIS = 0u;
	safety_endinit(pw_sfty, 1u);
	return 0;
}

static int pll_init_20mhz_200mhz(void)
{
	uint16_t pw_cpu;
	uint16_t pw_sfty;
	uint8_t smu_trap;
	int rc;

	pw_cpu = IfxScuWdt_getCpuWatchdogPasswordInline(&MODULE_SCU.WDTCPU[0]);
	pw_sfty = IfxScuWdt_getSafetyWatchdogPasswordInline();

	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 0u);
	smu_trap = SCU_TRAPDIS.B.SMUT;
	SCU_TRAPDIS.B.SMUT = 1u;
	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 1u);

	safety_endinit(pw_sfty, 0u);
	rc = select_pll_input();
	safety_endinit(pw_sfty, 1u);
	if (!rc) {
		safety_endinit(pw_sfty, 0u);
		rc = select_pll_clock();
		safety_endinit(pw_sfty, 1u);
	}
	if (!rc) {
		rc = ramp_pll(pw_cpu, pw_sfty);
	}

	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 0u);
	SCU_TRAPCLR.B.SMUT = 1u;
	SCU_TRAPDIS.B.SMUT = smu_trap;
	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 1u);

	return rc;
}

void ulmk_board_i2c0_hw_init(void);

static void bsp_enable_console_clocks(void)
{
	uint16_t pw_cpu;
	uint16_t pw_sfty;

	/*
	 * STM0 CLC: CPU EndInit (iLLD).  ASCLIN0 CLC: also unlock Safety —
	 * with ENIDIS=0 (button/PORST / hot-attach without CBS), a CPU-only
	 * unlock leaves ASCLIN0.CLC.DISR stuck at 1 while STM0 enables fine.
	 */
	pw_cpu  = IfxScuWdt_getCpuWatchdogPasswordInline(&MODULE_SCU.WDTCPU[0]);
	pw_sfty = IfxScuWdt_getSafetyWatchdogPasswordInline();
	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 0u);
	safety_endinit(pw_sfty, 0u);
	MODULE_ASCLIN0.CLC.U = 0u;
	MODULE_STM0.CLC.U = 0u;
	MODULE_STM1.CLC.U = 0u;
	MODULE_STM2.CLC.U = 0u;
	__dsync();
	safety_endinit(pw_sfty, 1u);
	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 1u);

	/* Only the kernel tick is mandatory. Probe optional clocks after BSS. */
	WAIT_FOR(!MODULE_STM0.CLC.B.DISS, SCU_SETTLE_LIMIT, boot_stop(BOOT_STM0));
#if ULMK_CONFIG_ENABLE_SMP && ULMK_ARCH_NUM_CPU > 1
	WAIT_FOR(!MODULE_STM1.CLC.B.DISS, SCU_SETTLE_LIMIT, boot_stop(BOOT_STM1));
#endif
#if ULMK_CONFIG_ENABLE_SMP && ULMK_ARCH_NUM_CPU > 2
	WAIT_FOR(!MODULE_STM2.CLC.B.DISS, SCU_SETTLE_LIMIT, boot_stop(BOOT_STM2));
#endif
}

static void can_clock_init(void)
{
	uint16_t pw_cpu;
	uint16_t pw_sfty;

	WAIT_FOR(!MODULE_CAN.CLC.B.DISS, SCU_SETTLE_LIMIT, return);
	pw_cpu = IfxScuWdt_getCpuWatchdogPasswordInline(&MODULE_SCU.WDTCPU[0]);
	pw_sfty = IfxScuWdt_getSafetyWatchdogPasswordInline();
	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 0u);
	safety_endinit(pw_sfty, 0u);
	MODULE_CAN.MCR.B.CLKSEL = 0u;
	MODULE_CAN.MCR.B.CLKSEL = 1u;
	MODULE_CAN.FDR.B.STEP = 1023u;
	MODULE_CAN.FDR.B.DM = 1u;
	safety_endinit(pw_sfty, 1u);
	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 1u);
}

/* Optional MMIO bring-up for CAN / I2C / ADC / PWM demos, supervisor only. */
void ulmk_board_init_extra_periphs(void)
{
	uint16_t pw_cpu;
	uint16_t pw_sfty;

	pw_cpu  = IfxScuWdt_getCpuWatchdogPasswordInline(&MODULE_SCU.WDTCPU[0]);
	pw_sfty = IfxScuWdt_getSafetyWatchdogPasswordInline();
	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 0u);
	safety_endinit(pw_sfty, 0u);
	MODULE_I2C0.CLC.B.DISR = 0u;
	MODULE_VADC.CLC.B.DISR = 0u;
	MODULE_CAN.CLC.B.DISR = 0u;
	MODULE_CAN.CLC.B.EDIS = 1u;
	MODULE_GTM.CLC.B.DISR = 0u;
	safety_endinit(pw_sfty, 1u);
	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 1u);

	can_clock_init();
	ulmk_board_i2c0_hw_init();
}

/*
 * Full I2C0 kernel bring-up (CLC1, baud, GPCTL.PISEL).
 * Must run in supervisor context before any driver thread touches I2C.
 * Safe to call more than once (idempotent enough for boot).
 */
void ulmk_board_i2c0_hw_init(void)
{
	uint16_t pw_cpu;
	uint16_t pw_sfty;

	WAIT_FOR(!MODULE_I2C0.CLC.B.DISS, SCU_SETTLE_LIMIT, return);
	pw_cpu  = IfxScuWdt_getCpuWatchdogPasswordInline(&MODULE_SCU.WDTCPU[0]);
	pw_sfty = IfxScuWdt_getSafetyWatchdogPasswordInline();
	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 0u);
	safety_endinit(pw_sfty, 0u);
	MODULE_I2C0.CLC1.B.RMC = 1u;
	WAIT_FOR(MODULE_I2C0.CLC1.B.RMC == 1u, SCU_SETTLE_LIMIT, goto lock);
	MODULE_I2C0.CLC1.B.DISR = 0u;
	WAIT_FOR(!MODULE_I2C0.CLC1.B.DISS, SCU_SETTLE_LIMIT, goto lock);
	__dsync();
	MODULE_I2C0.ERRIRQSM.U = 0u;
	MODULE_I2C0.PIRQSM.U = 0u;
	MODULE_I2C0.IMSC.U = 0u;
	MODULE_I2C0.RUNCTRL.U = 0u;
	MODULE_I2C0.FDIVCFG.B.INC = 1u;
	MODULE_I2C0.FDIVCFG.B.DEC = 499u;
	MODULE_I2C0.TIMCFG.B.SDA_DEL_HD_DAT = 0x3Fu;
	MODULE_I2C0.TIMCFG.B.FS_SCL_LOW = 1u;
	MODULE_I2C0.TIMCFG.B.EN_SCL_LOW_LEN = 1u;
	MODULE_I2C0.TIMCFG.B.SCL_LOW_LEN = 0x20u;
	MODULE_I2C0.ACCEN0.U = 0xFFFFFFFFu;
	/*
	 * Full-word store — bitfield RMW (ld.w of GPCTL) class-4 trapped on
	 * standalone reset before OpenOCD's reset-end WDT poke.
	 */
	MODULE_I2C0.GPCTL.U = ULMK_BOARD_I2C0_PISEL;
lock:
	safety_endinit(pw_sfty, 1u);
	cpu_endinit(&MODULE_SCU.WDTCPU[0], pw_cpu, 1u);
}

/* Called after .bss clearing: sample hardware, not pre-relocation globals. */
uint64_t ulmk_board_ready_resources(void)
{
	uint64_t ready = 0u;

	if (!MODULE_ASCLIN0.CLC.B.DISS) {
		ready |= ULMK_BOARD_RESOURCE(ASCLIN0);
	}
	if (!MODULE_STM0.CLC.B.DISS) {
		ready |= ULMK_BOARD_RESOURCE(STM0);
	}
#if !ULMK_CONFIG_ENABLE_SMP
	if (!MODULE_STM1.CLC.B.DISS) {
		ready |= ULMK_BOARD_RESOURCE(STM1);
	}
#endif
	if (!MODULE_CAN.CLC.B.DISS && MODULE_CAN.MCR.B.CLKSEL == 1u &&
	    MODULE_CAN.FDR.B.DM == 1u && MODULE_CAN.FDR.B.STEP == 1023u) {
		ready |= ULMK_BOARD_RESOURCE(CAN);
	}
	if (!MODULE_I2C0.CLC.B.DISS && !MODULE_I2C0.CLC1.B.DISS &&
	    MODULE_I2C0.CLC1.B.RMC == 1u && MODULE_I2C0.FDIVCFG.B.INC == 1u &&
	    MODULE_I2C0.FDIVCFG.B.DEC == 499u) {
		ready |= ULMK_BOARD_RESOURCE(I2C0);
	}
	if (!MODULE_VADC.CLC.B.DISS) {
		ready |= ULMK_BOARD_RESOURCE(VADC);
	}
	if (!MODULE_GTM.CLC.B.DISS) {
		ready |= ULMK_BOARD_RESOURCE(GTM);
	}
	return ready;
}

void ulmk_board_init(void)
{
	int rc;

	/*
	 * Disable WDTs first so PLL lock / ramp waits cannot reset the core.
	 * EndInit still works with DR=1 (same as iLLD disable*Watchdog).
	 *
	 * Do NOT write CBS_OCNTRL (0xF000047C) from CPU code — that register
	 * is an OCDS/DAP unlock used by OpenOCD flash/reset-end.  A CPU store
	 * traps on standalone/button/PORST boot (red ESR0, no console).
	 *
	 * BTV/BIV/ISP/SYSCON are CPU-EndInit protected: arch_init programs
	 * them via ulmk_board_cpu_endinit_{clear,set} so button reset works
	 * without the debugger's CBS unlock.
	 */
	wdt_disable_cpu(&MODULE_SCU.WDTCPU[0]);
	wdt_disable_safety();

	/*
	 * TC275 Lite LED3 is wired to ESR0 (active low).  Clear the
	 * Application Reset Indicator so RCU releases the pin if SSW left
	 * ARI set after a prior warm reset.
	 *
	 * Must be a full-word store under Safety EndInit — bitfield RMW on
	 * ESROCFG class-4 traps on button/PORST (same pattern as I2C GPCTL).
	 * With debugger ENIDIS the RMW is silently allowed, which hid this.
	 */
	{
		uint16_t pw_sfty;

		pw_sfty = IfxScuWdt_getSafetyWatchdogPasswordInline();
		safety_endinit(pw_sfty, 0u);
		MODULE_SCU.ESROCFG.U = 0x2u; /* ARC=1 → clears ARI */
		safety_endinit(pw_sfty, 1u);
	}

	rc = pll_init_20mhz_200mhz();
	if (rc) {
		boot_stop(rc);
	}
	bsp_enable_console_clocks();
	ulmk_board_init_extra_periphs();
}

/*
 * CPU EndInit for the local core only.  Unlocking WDTCPU[n] from another
 * core spins forever on ENDINIT — secondaries hit this path from
 * ulmk_arch_irq_vectors_init / mpu_init.
 */
static Ifx_SCU_WDTCPU *local_wdt(void)
{
	uint32_t id = IfxCpu_getCoreIndex();

	/* AMP CPU2 can be outside the host's configured SMP CPU count. */
	if (id > 2u) {
		boot_stop(BOOT_WDT);
	}
	return &MODULE_SCU.WDTCPU[id];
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

/*
 * Disable this core's CPU WDT.  Must run on the target core — unlocking
 * WDTCPU[n] EndInit from another core spins forever on ENDINIT.
 * Idempotent: skip if DR already set (OCDS hil.cfg may disarm first).
 */
void ulmk_board_cpu_wdt_disable_self(void)
{
	Ifx_SCU_WDTCPU *wdt = local_wdt();

	if (!wdt->CON1.B.DR) {
		wdt_disable_cpu(wdt);
	}
}

/*
 * Start a secondary CPU — Infineon PC is only writable while debug-halted.
 * Sequence (iLLD IfxCpu_startCore + explicit halt-before-PC):
 *   1. DBGSR.HALT = 1 (halt) so PC accepts the write
 *   2. program PC
 *   3. PMCSR[cpu].REQSLP = Run under Safety EndInit
 *   4. DBGSR.HALT = 2 (run)
 * Do NOT touch that core's WDTCPU EndInit from CPU0 — that wait loops forever.
 */
void ulmk_board_cpu_start(uint32_t cpu_id, void (*entry)(void))
{
	Ifx_CPU *cpu;
	Ifx_CPU_DBGSR dbgsr;
	uint16_t pw_sfty;

	if (!entry || (cpu_id != 1u && cpu_id != 2u)) {
		return;
	}
	cpu = cpu_id == 1u ? &MODULE_CPU1 : &MODULE_CPU2;

	dbgsr = cpu->DBGSR;
	dbgsr.B.HALT = 1u;
	cpu->DBGSR = dbgsr;
	WAIT_FOR(cpu->DBGSR.B.HALT == 1u, SCU_SETTLE_LIMIT, boot_stop(BOOT_CPU_HALT));

	/*
	 * PC.B.PC occupies bits [31:1].  iLLD writes B.PC = entry>>1 which
	 * packs to the same word as (entry & ~1).
	 */
	cpu->PC.U = (uint32_t)(uintptr_t)entry & ~1u;
	__dsync();

	pw_sfty = IfxScuWdt_getSafetyWatchdogPasswordInline();
	safety_endinit(pw_sfty, 0u);
	/* REQSLP = 0 → Run (IfxScu_PMCSR_REQSLP_Run) */
	MODULE_SCU.PMCSR[cpu_id].B.REQSLP = 0u;
	safety_endinit(pw_sfty, 1u);

	dbgsr = cpu->DBGSR;
	dbgsr.B.HALT = ULMK_BOARD_DBGSR_HALT_RUN;
	cpu->DBGSR = dbgsr;
}
