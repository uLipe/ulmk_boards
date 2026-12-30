/* SPDX-License-Identifier: MIT */
#include <stddef.h>
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "uart_internal.h"
#include "../../common/_scalar.h"

static int uart_call(uint8_t n, uint32_t op, uint32_t value, uint8_t *out)
{
	ulmk_msg_t msg = scalar_request(op, value);
	uint32_t byte;
	int rc;

	if (n >= UART_MAX) {
		return ULMK_ESRCH;
	}
	rc = scalar_call(g_uart_eps[n], &msg, &byte);
	if (rc == ULMK_OK && out) {
		*out = (uint8_t)byte;
	}
	return rc;
}

int uart_tx_byte(uint8_t n, uint8_t byte)
{
	return uart_call(n, UART_MSG_TX_BYTE, byte, NULL);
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
	return uart_call(n, UART_MSG_RX_BYTE, 0u, out);
}

int uart_rx_byte_nb(uint8_t n, uint8_t *out)
{
	return uart_call(n, UART_MSG_RX_BYTE_NB, 0u, out);
}

int uart_set_baud(uint8_t n, uint32_t baud)
{
	return uart_call(n, UART_MSG_SET_BAUD, baud, NULL);
}
