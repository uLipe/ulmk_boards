/* SPDX-License-Identifier: MIT */
#include <uart/_protocol.h>
#include "uart_internal.h"

static ulmk_ep_t endpoint(uint8_t n)
{
	return n < UART_MAX ? g_uart_eps[n] : ULMK_EP_INVALID;
}

int uart_tx_byte(uint8_t n, uint8_t byte)
{
	return uart_call(endpoint(n), UART_MSG_TX, byte);
}

int uart_tx_buf(uint8_t n, const uint8_t *buf, size_t len)
{
	size_t i;
	int rc;

	if (!buf) {
		return ULMK_EINVAL;
	}
	for (i = 0u; i < len; i++) {
		rc = uart_tx_byte(n, buf[i]);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	return ULMK_OK;
}

int uart_rx_byte(uint8_t n, uint8_t *out)
{
	return uart_receive(endpoint(n), out, true, NULL);
}

int uart_rx_byte_nb(uint8_t n, uint8_t *out)
{
	return uart_receive(endpoint(n), out, false, NULL);
}

int uart_set_baud(uint8_t n, uint32_t baud)
{
	return uart_call(endpoint(n), UART_MSG_SET_BAUD, baud);
}
