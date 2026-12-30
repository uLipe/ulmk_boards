/* SPDX-License-Identifier: MIT */
#ifndef UL_ASCLIN_HARDWARE_H
#define UL_ASCLIN_HARDWARE_H

#include <asclin.h>
#include <uart/_hardware.h>

#define ASCLIN_DENOM		3072u

struct uart {
	void *regs;
};

#define ASCLIN_NOTIF_TX		0u
#define ASCLIN_NOTIF_RX		1u
#define ASCLIN_TX_IRQ		ULMK_BOARD_IRQ_ASCLIN0_TX
#define ASCLIN_RX_IRQ		ULMK_BOARD_IRQ_ASCLIN0_RX

struct uart_args {
	struct uart uart;
	struct uart_instance service;
	asclin_pins_t pins;
	uint32_t fa_hz;
	uint16_t numer;
	ulmk_notif_t notif;
#ifdef ULMK_USERSPACE_DRIVERS
	ulmk_tid_t server;
#endif
	bool tx_bound;
	bool rx_bound;
};

static inline uint16_t baud_numerator(uint32_t baud, uint32_t fa_hz)
{
	uint64_t numer;

	if (!baud || baud > fa_hz / 16u) {
		return 0u;
	}
	numer = (uint64_t)baud * ASCLIN_DENOM * 16u + fa_hz / 2u;
	return (uint16_t)(numer / fa_hz);
}

#endif
