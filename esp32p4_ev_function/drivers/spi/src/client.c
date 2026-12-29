/* SPDX-License-Identifier: MIT */
#include "_spi.h"

static int transfer(uint8_t n, uint32_t label, const uint8_t *tx,
		    uint8_t *rx, uint32_t len)
{
	ulmk_msg_t msg;
	int rc;

	if (n >= ULMK_BOARD_SPI_MAX || g_spi_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	rc = spi_pack_request(&msg, label, tx, len);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = ulmk_ep_call(g_spi_eps[n], &msg);
	if (rc != ULMK_OK) {
		return rc;
	}
	return spi_unpack_reply(&msg, rx, len);
}

int spi_transfer(uint8_t n, const uint8_t *tx, uint8_t *rx, uint32_t len)
{
	return transfer(n, SPI_MSG_XFER, tx, rx, len);
}

int spi_loopback(uint8_t n, const uint8_t *tx, uint8_t *rx, uint32_t len)
{
	return transfer(n, SPI_MSG_LOOP, tx, rx, len);
}
