/* SPDX-License-Identifier: MIT */
#ifndef UL_LINUM_UART_HARDWARE_H
#define UL_LINUM_UART_HARDWARE_H

#include <uart.h>
#include <uart/_hardware.h>

struct uart_args {
	uart_pins_t  pins;
	uint32_t     baud;
	uint32_t     pclk_hz;
	struct uart_instance service;
	ulmk_notif_t irq_notif;
	uint8_t      srpn;
	void *regs;
};

static inline uint32_t uart_min_baud(uint32_t pclk_hz)
{
	/* BRR holds a 16-bit divider with oversampling by 16. */
	return pclk_hz / UINT16_MAX + (pclk_hz % UINT16_MAX != 0u);
}

#endif
