/* SPDX-License-Identifier: MIT */
#include <ulmk/microkernel.h>
#include <stdint.h>
#include <stddef.h>
#include "asclin_internal.h"

static int asclin_call(uint8_t n, uint32_t op, uint32_t arg, uint8_t *out)
{
	ulmk_msg_t msg = asclin_request(op, arg);
	int rc;

	if (n >= ASCLIN_MAX || g_asclin_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	rc = ulmk_ep_call(g_asclin_eps[n], &msg);
	return rc == ULMK_OK ? asclin_result(&msg, out) : rc;
}

int asclin_tx_byte(uint8_t n, uint8_t byte)
{
	return asclin_call(n, ASCLIN_MSG_TX_BYTE, byte, NULL);
}

int asclin_tx_buf(uint8_t n, const uint8_t *buf, size_t len)
{
	size_t i;
	int rc;

	if (!buf && len) {
		return ULMK_EINVAL;
	}
	for (i = 0u; i < len; i++) {
		rc = asclin_tx_byte(n, buf[i]);
		if (rc != ULMK_OK) {
			return (i == 0u) ? rc : (int)i;
		}
	}
	return (int)len;
}

int asclin_rx_byte(uint8_t n, uint8_t *out)
{
	return asclin_call(n, ASCLIN_MSG_RX_BYTE, 0u, out);
}

int asclin_rx_byte_nb(uint8_t n, uint8_t *out)
{
	return asclin_call(n, ASCLIN_MSG_RX_BYTE_NB, 0u, out);
}

int asclin_set_baud(uint8_t n, uint32_t baud)
{
	return asclin_call(n, ASCLIN_MSG_SET_BAUD, baud, NULL);
}
