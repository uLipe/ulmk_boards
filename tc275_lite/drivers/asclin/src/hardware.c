/* SPDX-License-Identifier: MIT */
#include <pinmux.h>
#include "_tc27d.h"

int uart_hw_start(struct uart_args *a)
{
	pinmux_cfg_t cfg = {
		.port = a->pins.tx_port, .pin = a->pins.tx_pin,
		.dir = PINMUX_DIR_OUT, .alt = ULMK_BOARD_ASCLIN0_TX_ALT
	};
	int rc;

	rc = uart_map(&a->uart);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = pinmux_config(0u, &cfg);
	if (rc != ULMK_OK) {
		return rc;
	}
	cfg = (pinmux_cfg_t){
		.port = a->pins.rx_port, .pin = a->pins.rx_pin,
		.dir = PINMUX_DIR_IN, .pull = PINMUX_PULL_UP
	};
	rc = pinmux_config(0u, &cfg);
	return rc == ULMK_OK ? uart_configure(&a->uart, a->pins.rx_alti, a->numer) : rc;
}

static int wait_fifo(struct uart *uart, ulmk_notif_t notif, bool tx)
{
	uint8_t irq = tx ? ASCLIN_TX_IRQ : ASCLIN_RX_IRQ;
	uint32_t mask = 1u << (tx ? ASCLIN_NOTIF_TX : ASCLIN_NOTIF_RX);
	uint32_t bits;
	int ack;
	int rc;

	fifo_clear(uart, tx);
	/* The fast path may already have consumed a notified transition. */
	(void)ulmk_notif_poll(notif, mask);
	rc = ulmk_irq_ack(irq);
	if (rc != ULMK_OK) {
		return rc;
	}
	fifo_irq(uart, tx, true);
	/* A transition before enable needs no IRQ. A stale notification
	 * alone never authorizes an empty read or a full FIFO write. */
	if (!fifo_ready(uart, tx)) {
		rc = ulmk_notif_wait(notif, mask, &bits);
	}
	fifo_irq(uart, tx, false);
	fifo_clear(uart, tx);
	ack = ulmk_irq_ack(irq);
	if (rc != ULMK_OK || ack != ULMK_OK) {
		return rc == ULMK_OK ? ack : rc;
	}
	return fifo_ready(uart, tx) ? ULMK_OK : ULMK_ETIMEOUT;
}

int uart_hw_baud(struct uart_args *a, uint32_t baud)
{
	uint16_t numer = baud_numerator(baud, a->fa_hz);

	if (!numer) {
		return ULMK_EINVAL;
	}
	set_divider(&a->uart, numer);
	return ULMK_OK;
}

int uart_hw_tx(struct uart_args *a, uint8_t byte)
{
	int rc;

	if (!fifo_ready(&a->uart, true)) {
		rc = wait_fifo(&a->uart, a->notif, true);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	transfer_byte(&a->uart, true, &byte);
	return ULMK_OK;
}

int uart_hw_rx(struct uart_args *a, uint8_t *out, bool blocking)
{
	int rc;

	if (!fifo_ready(&a->uart, false)) {
		if (!blocking) {
			return ULMK_ETIMEOUT;
		}
		rc = wait_fifo(&a->uart, a->notif, false);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	transfer_byte(&a->uart, false, out);
	return ULMK_OK;
}

int uart_hw_drain(struct uart_args *a)
{
	/* Only FIFO IRQs are routed; TFL cannot prove the last stop bit. */
	(void)a;
	return ULMK_ENOTSUP;
}
