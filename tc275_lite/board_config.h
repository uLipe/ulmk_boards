/* SPDX-License-Identifier: MIT */
/*
 * tc275_lite/board_config.h — SoC / platform constants for TC275 Lite Kit.
 *
 * Single-core bring-up: CPU0 only (no SMP).  Console is ASCLIN0 on P14.0/P14.1
 * via the onboard USB–UART bridge (userspace driver thread, not kernel printk).
 */

#ifndef ULMK_BOARD_CONFIG_H
#define ULMK_BOARD_CONFIG_H

#include <ulmk/resources.h>

/* Only the userspace console owns ASCLIN0; the kernel has no output sink. */
#define ULMK_BOARD_CONSOLE_BANNER	1

#define ULMK_BOARD_RESOURCE(name)	(UINT64_C(1) << ULMK_RESOURCE_ID_##name)

/*
 * SMP targets CPU0 + CPU1 + CPU2.  Cores are treated as symmetric for
 * affinity (TC1.6P / TC1.6E differences are ignored for scheduler tests).
 * UP builds still compile with NUM_CPU=3 but only CPU0 is started unless
 * ULMK_CONFIG_ENABLE_SMP=1.
 */
#ifndef ULMK_ARCH_NUM_CPU
#define ULMK_ARCH_NUM_CPU		3
#endif

/* ── Clocks (20 MHz crystal → 200 MHz PLL in board_init) ───────────────── */

#define ULMK_BOARD_FOSC_HZ		20000000u
#define ULMK_BOARD_FCPU_HZ		200000000u
/*
 * ASCLIN CSR=ascFastClock → fBaud2 = fMAX / CCUCON0.BAUD2DIV.
 * iLLD 200 MHz profile sets BAUD2DIV=1 → 200 MHz (not fSPB).
 */
#define ULMK_BOARD_FA_HZ		200000000u

/* ── IRQ: AURIX Service Request (SRC) block — TC27x layout ───────────── */

#define ULMK_BOARD_SRC_BASE		ULMK_DT_SRC_BASE
/* TC27D SRC.SRCR.SRE is bit 10 (TOS starts at bit 11). */
#define ULMK_BOARD_SRC_SRE_BIT		10u
#define ULMK_BOARD_SRC_STM0_SR0		(ULMK_BOARD_SRC_BASE + 0x490u)
#define ULMK_BOARD_SRC_STM0_SR1		(ULMK_BOARD_SRC_BASE + 0x494u)
#define ULMK_BOARD_SRC_STM1_SR0		(ULMK_BOARD_SRC_BASE + 0x498u)
#define ULMK_BOARD_SRC_STM2_SR0		(ULMK_BOARD_SRC_BASE + 0x4a0u)
#define ULMK_BOARD_SRC_ASCLIN0_TX	(ULMK_BOARD_SRC_BASE + 0x080u)
#define ULMK_BOARD_SRC_ASCLIN0_RX	(ULMK_BOARD_SRC_BASE + 0x084u)
#define ULMK_BOARD_SRC_VADC_G0_SR0	(ULMK_BOARD_SRC_BASE + 0x980u)
#define ULMK_BOARD_SRC_CAN0_INT0	(ULMK_BOARD_SRC_BASE + 0x900u)
#define ULMK_BOARD_SRC_I2C0_P		(ULMK_BOARD_SRC_BASE + 0x314u)
/* SCU ERU OGU0 → SRC_SCUERU0 (gpio_subscribe edge IRQ) */
#define ULMK_BOARD_SRC_SCU_ERU0		(ULMK_BOARD_SRC_BASE + 0xcd4u)
/*
 * GPSR software IRQ — one SR0 node per core group (iLLD SRC_GPSR00/10/20).
 * TC27x UM §16.5: trigger ONLY via SRC.SETR or INT_SRBx[y] (y=SR index).
 * Program SRC.TOS to the target CPU, SRE=1, then SETR and/or SRB TRIGy.
 */
#define ULMK_BOARD_SRC_GPSR00		(ULMK_BOARD_SRC_BASE + 0x1000u)
#define ULMK_BOARD_SRC_GPSR10		(ULMK_BOARD_SRC_BASE + 0x1020u)
#define ULMK_BOARD_SRC_GPSR20		(ULMK_BOARD_SRC_BASE + 0x1040u)
/* Service Request Broadcast — INT_SRB0/1/2 (iLLD IfxInt_reg.h) */
#define ULMK_BOARD_INT_SRB0		(ULMK_DT_INT_BASE + 0x10u)
#define ULMK_BOARD_INT_SRB1		(ULMK_DT_INT_BASE + 0x14u)
#define ULMK_BOARD_INT_SRB2		(ULMK_DT_INT_BASE + 0x18u)

/*
 * Secondary CPU program counter + debug halt — iLLD TC27D IfxCpu_reg.h.
 * Write PC.B.PC = entry>>1, then DBGSR.HALT = 2 to run.
 *   CPU1 MODULE @ 0xF8830000
 *   CPU2 MODULE @ 0xF8850000
 */
#define ULMK_BOARD_CPU1_PC		(ULMK_DT_CPU1_BASE + 0xfe08u)
#define ULMK_BOARD_CPU1_DBGSR		(ULMK_DT_CPU1_BASE + 0xfd00u)
#define ULMK_BOARD_CPU2_PC		(ULMK_DT_CPU2_BASE + 0xfe08u)
#define ULMK_BOARD_CPU2_DBGSR		(ULMK_DT_CPU2_BASE + 0xfd00u)
#define ULMK_BOARD_DBGSR_HALT_RUN	0x2u	/* write to HALT[1:0] */

/* SRPN allocation (CPU0) — one priority per service request line. */
#define ULMK_BOARD_IRQ_STM0		2u
#define ULMK_BOARD_IRQ_ASCLIN0_TX	3u
#define ULMK_BOARD_IRQ_ASCLIN0_RX	4u
#define ULMK_BOARD_IRQ_VADC_G0		5u
#define ULMK_BOARD_IRQ_CAN0		6u
#define ULMK_BOARD_IRQ_I2C0_P		7u
#define ULMK_BOARD_IRQ_IPI		8u	/* GPSR soft resched */
#define ULMK_BOARD_IRQ_GPIO_ERU		9u	/* SCU ERU0 */
#define ULMK_BOARD_IRQ_STM1_ATTACH	12u	/* STM1 CMP0 attach blinky (UP) */

/* ── Timer peripheral — one STM per core (IfxStm_reg.h MODULE_STMx) ─────── */

#define ULMK_BOARD_STM0_BASE		ULMK_DT_STM0_BASE
#define ULMK_BOARD_STM1_BASE		ULMK_DT_STM1_BASE
#define ULMK_BOARD_STM2_BASE		ULMK_DT_STM2_BASE
/* fSTM follows fSPB; with PLL@200 MHz and SPB div=2 → 100 MHz. */
#define ULMK_BOARD_FSTM_HZ		100000000u

/* ── Driver instance limits (n = 0 .. MAX-1) ───────────────────────────── */

#define ULMK_BOARD_PINMUX_MAX		1u
#define ULMK_BOARD_GPIO_MAX		1u
#define ULMK_BOARD_ASCLIN_MAX		1u	/* ASCLIN0 console */
#define ULMK_BOARD_I2C_MAX		1u	/* I2C0 */
#define ULMK_BOARD_CAN_MAX		1u	/* MultiCAN node 0 */
#define ULMK_BOARD_ADC_MAX		1u	/* logical channels (pot) */
#define ULMK_BOARD_PWM_MAX		2u	/* TOM channels → LED1/LED2 */

/* ── ASCLIN0 (USB virtual COM on Lite Kit) ─────────────────────────────── */

#define ULMK_BOARD_ASCLIN0_BASE		ULMK_DT_ASCLIN0_BASE
#define ULMK_BOARD_CONSOLE_BAUD		115200u
#define ULMK_BOARD_ASCLIN0_TX_PORT	14u
#define ULMK_BOARD_ASCLIN0_TX_PIN	0u
#define ULMK_BOARD_ASCLIN0_TX_ALT	2u
#define ULMK_BOARD_ASCLIN0_RX_PORT	14u
#define ULMK_BOARD_ASCLIN0_RX_PIN	1u
#define ULMK_BOARD_ASCLIN0_RX_ALTI	0u

/* ── Lite Kit peripherals (thin userspace drivers) ─────────────────────── */

#define ULMK_BOARD_VADC_BASE		ULMK_DT_VADC_BASE
/* Lite Kit pot on AN0 → VADC G0CH0; VAREF = VDDM = 3.3 V. */
#define ULMK_BOARD_VADC_VAREF_MV	3300u
#define ULMK_BOARD_ADC0_GROUP		0u
#define ULMK_BOARD_ADC0_CHANNEL		0u
/* Compat aliases for older demos. */
#define ULMK_BOARD_ADC_POT_GROUP	ULMK_BOARD_ADC0_GROUP
#define ULMK_BOARD_ADC_POT_CHANNEL	ULMK_BOARD_ADC0_CHANNEL

#define ULMK_BOARD_I2C0_BASE		ULMK_DT_I2C0_BASE
/*
 * Lite Kit I2C0 (X1 header + Shield2Go/Arduino share the same module):
 *   SCL  P15.4  alt6  PISEL=c   (also P13.1 on shield)
 *   SDA  P15.5  alt6  PISEL=c   (also P13.2 on shield)
 * Needs external pull-ups on the bus (shield modules usually provide them).
 */
#define ULMK_BOARD_I2C0_SCL_PORT	15u
#define ULMK_BOARD_I2C0_SCL_PIN		4u
#define ULMK_BOARD_I2C0_SCL_ALT		6u
#define ULMK_BOARD_I2C0_SDA_PORT	15u
#define ULMK_BOARD_I2C0_SDA_PIN		5u
#define ULMK_BOARD_I2C0_SDA_ALT		6u
#define ULMK_BOARD_I2C0_PISEL		2u	/* IfxI2c_PinSelect_c */
#define ULMK_BOARD_I2C0_BITRATE_HZ	100000u
#define ULMK_BOARD_CAN_BASE		ULMK_DT_CAN_BASE
/*
 * Lite Kit TLE9251V ↔ MultiCAN node 0:
 *   TX  P20.8  TXDCAN0  (alt5)
 *   RX  P20.7  RXDCAN0B (RXSEL=b)
 *   #NEN P20.6  GPIO out low → transceiver normal mode
 */
#define ULMK_BOARD_CAN_TX_PORT		20u
#define ULMK_BOARD_CAN_TX_PIN		8u
#define ULMK_BOARD_CAN_TX_ALT		5u
#define ULMK_BOARD_CAN_RX_PORT		20u
#define ULMK_BOARD_CAN_RX_PIN		7u
#define ULMK_BOARD_CAN_RX_ALTI		1u	/* RXSEL = b */
#define ULMK_BOARD_CAN_NEN_PORT		20u
#define ULMK_BOARD_CAN_NEN_PIN		6u
#define ULMK_BOARD_GTM_BASE		ULMK_DT_GTM_BASE
/* GTM cluster clock follows fSPB after board_init PLL (200 MHz / 2). */
#define ULMK_BOARD_FGTM_HZ		100000000u
#define ULMK_BOARD_GTM_TOM0_BASE	(ULMK_BOARD_GTM_BASE + 0x8000u)
#define ULMK_BOARD_GTM_CMU_BASE		(ULMK_BOARD_GTM_BASE + 0x300u)
#define ULMK_BOARD_GTM_TOUTSEL_BASE	(ULMK_BOARD_GTM_BASE + 0x9fd30u)

/*
 * Lite Kit LEDs ← GTM TOM0 (active-low, port alt1):
 *   PWM0 / LED1 P00.5 ← TOM0_CH12 / TOUT14 / ToutSel_a
 *   PWM1 / LED2 P00.6 ← TOM0_CH13 / TOUT15 / ToutSel_a
 */
#define ULMK_BOARD_PWM0_PORT		0u
#define ULMK_BOARD_PWM0_PIN		5u
#define ULMK_BOARD_PWM0_ALT		1u
#define ULMK_BOARD_PWM0_TOM_CH		12u
#define ULMK_BOARD_PWM0_TOUT		14u
#define ULMK_BOARD_PWM1_PORT		0u
#define ULMK_BOARD_PWM1_PIN		6u
#define ULMK_BOARD_PWM1_ALT		1u
#define ULMK_BOARD_PWM1_TOM_CH		13u
#define ULMK_BOARD_PWM1_TOUT		15u

/* LED1 P00.5, LED2 P00.6 (active-low); Button1 P00.7; pot AN0. */
#define ULMK_BOARD_LED1_PORT		0u
#define ULMK_BOARD_LED1_PIN		5u
#define ULMK_BOARD_LED2_PORT		0u
#define ULMK_BOARD_LED2_PIN		6u
#define ULMK_BOARD_BUTTON_PORT		0u
#define ULMK_BOARD_BUTTON_PIN		7u

/* ── Memory map (MPU coarse regions; must match memory.ld ORIGIN) ──────── */

#define ULMK_BOARD_FLASH_BASE		ULMK_DT_KERNEL_FLASH_NC_BASE
#define ULMK_BOARD_FLASH_SIZE		ULMK_DT_KERNEL_FLASH_NC_SIZE
#define ULMK_BOARD_RAM_BASE		ULMK_DT_KERNEL_RAM_BASE
#define ULMK_BOARD_RAM_SIZE		ULMK_DT_KERNEL_RAM_SIZE
#define ULMK_BOARD_PERIPH_BASE		ULMK_DT_PERIPH_BASE
#define ULMK_BOARD_PERIPH_SIZE		ULMK_DT_PERIPH_SIZE

/* No QEMU virt console — kernel printk is a no-op on this board. */
#define ULMK_BOARD_HAVE_VIRT_CONSOLE	0

/* ── Arch / kernel quirks ──────────────────────────────────────────────── */

/*
 * UP: WAIT.  SMP: arch idle uses NOP so GPSR/STM IRQs are taken without
 * relying on WAIT wakeup (see ulmk_arch_cpu_idle).
 */
#define ULMK_BOARD_IDLE_IS_WAIT		1
#define ULMK_BOARD_MPU_NUM_DPR		16
#define ULMK_BOARD_MPU_NUM_CPR		8

/*
 * TriCore ISA: TC275 CPU0 is TC1.6E → 1.6.1.  QEMU tc3xx boards use 1.6.2.
 * Arch code may branch on these when a silicon difference appears.
 */
#define ULMK_BOARD_TRICORE_ISA_MAJOR	1
#define ULMK_BOARD_TRICORE_ISA_MINOR	6
#define ULMK_BOARD_TRICORE_ISA_PATCH	1

/* HIL boot milestones — g_ulmk_board_hil_scratch in .user_bss (nm the ELF). */

#endif /* ULMK_BOARD_CONFIG_H */
