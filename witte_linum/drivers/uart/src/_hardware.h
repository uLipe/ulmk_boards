/* SPDX-License-Identifier: MIT */
#ifndef UL_UART_HARDWARE_H
#define UL_UART_HARDWARE_H

#include <uart.h>

struct uart_args {
	uart_pins_t  pins;
	uint32_t     baud;
	uint32_t     pclk_hz;
	ulmk_ep_t    ep;
	ulmk_notif_t irq_notif;
	uint8_t      srpn;
	void *regs;
};

static inline uint32_t uart_min_baud(uint32_t pclk_hz)
{
	/* BRR holds a 16-bit divider with oversampling by 16. */
	return pclk_hz / UINT16_MAX + (pclk_hz % UINT16_MAX != 0u);
}

int uart_hw_start(struct uart_args *a);
int uart_hw_tx(struct uart_args *a, uint8_t byte);
int uart_hw_rx(struct uart_args *a, uint8_t *out, int blocking);
int uart_hw_baud(struct uart_args *a, uint32_t baud);
#ifdef ULMK_USERSPACE_DRIVERS
int uart_hw_drain(struct uart_args *a);
#endif

#endif
