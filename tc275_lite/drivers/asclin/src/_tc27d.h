/* SPDX-License-Identifier: MIT */
#ifndef UL_ASCLIN_TC27D_H
#define UL_ASCLIN_TC27D_H

#include <asclin.h>
#include "IfxAsclin_reg.h"
#include "Asclin/Std/IfxAsclin.h"

#define ASCLIN_CLK_SETTLE	100000u
#define ASCLIN_DENOM		3072u

struct uart {
	Ifx_ASCLIN *regs;
};

/* IfxAsclin_setClockSource waits indefinitely for CSR.CON. */
static int set_clock(Ifx_ASCLIN *asc, IfxAsclin_ClockSource src)
{
	bool connected = src != IfxAsclin_ClockSource_noClock;
	uint32_t spin;

	asc->CSR.B.CLKSEL = src;
	for (spin = 0; spin < ASCLIN_CLK_SETTLE; spin++) {
		if (IfxAsclin_getClockStatus(asc) == connected) {
			return ULMK_OK;
		}
	}
	return ULMK_ETIMEOUT;
}

static uint16_t baud_numerator(uint32_t baud, uint32_t fa_hz)
{
	uint64_t numer;

	if (!baud || baud > fa_hz / 16u) {
		return 0u;
	}
	numer = (uint64_t)baud * ASCLIN_DENOM * 16u + fa_hz / 2u;
	return (uint16_t)(numer / fa_hz);
}

static void set_divider(struct uart *uart, uint16_t numer)
{
	IfxAsclin_setDenominator(uart->regs, ASCLIN_DENOM);
	IfxAsclin_setNumerator(uart->regs, numer);
}

static void reset_fifos(Ifx_ASCLIN *asc)
{
	const Ifx_ASCLIN_TXFIFOCON tx = {
		.B = { .INTLEVEL = IfxAsclin_TxFifoInterruptLevel_15,
		       .INW = IfxAsclin_TxFifoInletWidth_1, .ENO = 1 }
	};
	const Ifx_ASCLIN_RXFIFOCON rx = {
		/* RFL fires when FILL > INTLEVEL, so one byte needs level 0. */
		.B = { .INTLEVEL = IfxAsclin_RxFifoInterruptLevel_1,
		       .OUTW = IfxAsclin_RxFifoOutletWidth_1, .ENI = 1 }
	};

	/* FLUSH is write-only; a field RMW can lose ENO/ENI. */
	asc->TXFIFOCON.U = (Ifx_ASCLIN_TXFIFOCON){ .B.FLUSH = 1 }.U;
	asc->TXFIFOCON.U = tx.U;
	asc->RXFIFOCON.U = (Ifx_ASCLIN_RXFIFOCON){ .B.FLUSH = 1 }.U;
	asc->RXFIFOCON.U = rx.U;
}

static int uart_map(struct uart *uart)
{
	uart->regs = ulmk_mem_map((void *)(uintptr_t)ULMK_DT_ASCLIN0_BASE,
				  ULMK_DT_ASCLIN0_SIZE, ULMK_PERM_READ | ULMK_PERM_WRITE,
				  ULMK_MMAP_PERIPH);
	return uart->regs ? ULMK_OK : ULMK_EPERM;
}

static int uart_configure(struct uart *uart, uint8_t input, uint16_t numer)
{
	Ifx_ASCLIN *asc = uart->regs;
	int rc;

	rc = set_clock(asc, IfxAsclin_ClockSource_noClock);
	if (rc != ULMK_OK) {
		return rc;
	}
	IfxAsclin_setRxInput(asc, (IfxAsclin_RxInputSelect)input);
	IfxAsclin_setPrescaler(asc, 1u);
	IfxAsclin_setOversampling(asc, IfxAsclin_OversamplingFactor_16);
	IfxAsclin_setSamplePointPosition(asc, IfxAsclin_SamplePointPosition_9);
	IfxAsclin_setSampleMode(asc, IfxAsclin_SamplesPerBit_three);
	IfxAsclin_setFrameMode(asc, IfxAsclin_FrameMode_initialise);
	IfxAsclin_setStopBit(asc, IfxAsclin_StopBit_1);
	IfxAsclin_enableParity(asc, FALSE);
	IfxAsclin_setShiftDirection(asc, IfxAsclin_ShiftDirection_lsbFirst);
	IfxAsclin_setDataLength(asc, IfxAsclin_DataLength_8);
	set_divider(uart, numer);
	IfxAsclin_setTxFifoInletWidth(asc, IfxAsclin_TxFifoInletWidth_1);
	IfxAsclin_setRxFifoOutletWidth(asc, IfxAsclin_RxFifoOutletWidth_1);
	IfxAsclin_setTxFifoInterruptLevel(asc, IfxAsclin_TxFifoInterruptLevel_15);
	IfxAsclin_setRxFifoInterruptLevel(asc, IfxAsclin_RxFifoInterruptLevel_1);
	IfxAsclin_setFrameMode(asc, IfxAsclin_FrameMode_asc);
	rc = set_clock(asc, IfxAsclin_ClockSource_ascFastClock);
	if (rc != ULMK_OK) {
		return rc;
	}
	IfxAsclin_disableAllFlags(asc);
	IfxAsclin_clearAllFlags(asc);
	reset_fifos(asc);
	return ULMK_OK;
}

static bool fifo_ready(struct uart *uart, bool tx)
{
	return tx ? IfxAsclin_getTxFifoFillLevel(uart->regs) < 16u :
		    IfxAsclin_getRxFifoFillLevel(uart->regs) != 0u;
}

static void fifo_clear(struct uart *uart, bool tx)
{
	if (tx) {
		IfxAsclin_clearTxFifoFillLevelFlag(uart->regs);
	} else {
		IfxAsclin_clearRxFifoFillLevelFlag(uart->regs);
	}
}

static void fifo_irq(struct uart *uart, bool tx, bool enable)
{
	if (tx) {
		IfxAsclin_enableTxFifoFillLevelFlag(uart->regs, enable);
	} else {
		IfxAsclin_enableRxFifoFillLevelFlag(uart->regs, enable);
	}
}

static void transfer_byte(struct uart *uart, bool tx, uint8_t *byte)
{
	if (tx) {
		IfxAsclin_writeTxData(uart->regs, *byte);
	} else {
		*byte = (uint8_t)IfxAsclin_readRxData(uart->regs);
	}
}

#endif
