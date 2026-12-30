/* SPDX-License-Identifier: MIT */
#include <uart/_protocol.h>
#include "asclin_internal.h"

static ulmk_ep_t endpoint(uint8_t n)
{
	return n < ASCLIN_MAX ? g_asclin_eps[n] : ULMK_EP_INVALID;
}

int asclin_tx_byte(uint8_t n, uint8_t byte)
{
	return uart_call(endpoint(n), UART_MSG_TX, byte);
}

int asclin_tx_buf(uint8_t n, const uint8_t *buf, size_t len)
{
	return uart_write_bytes(endpoint(n), buf, len);
}

int asclin_rx_byte(uint8_t n, uint8_t *out)
{
	return uart_receive(endpoint(n), out, true, NULL);
}

int asclin_rx_byte_nb(uint8_t n, uint8_t *out)
{
	return uart_receive(endpoint(n), out, false, NULL);
}

int asclin_set_baud(uint8_t n, uint32_t baud)
{
	return uart_call(endpoint(n), UART_MSG_SET_BAUD, baud);
}
