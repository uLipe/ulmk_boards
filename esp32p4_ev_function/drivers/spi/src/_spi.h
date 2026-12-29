/* SPDX-License-Identifier: MIT */
#ifndef UL_SPI_INTERNAL_H
#define UL_SPI_INTERNAL_H

#include <stdint.h>
#include <ulmk/microkernel.h>
#include "board_config.h"
#include "spi.h"

#define SPI_MSG_XFER	1u
#define SPI_MSG_LOOP	2u
#define SPI_IPC_MAX	16u

extern ulmk_ep_t g_spi_eps[ULMK_BOARD_SPI_MAX];

/* Requests reserve words 0 and 1 for length and padding; replies only status. */
static inline void spi_pack(uint32_t *words, const uint8_t *data, uint32_t len)
{
	uint32_t i;

	for (i = 0u; i < len; i++) {
		words[i / 4u] |= (uint32_t)data[i] << ((i % 4u) * 8u);
	}
}

static inline void spi_unpack(const uint32_t *words, uint8_t *data, uint32_t len)
{
	uint32_t i;

	for (i = 0u; i < len; i++) {
		data[i] = (uint8_t)(words[i / 4u] >> ((i % 4u) * 8u));
	}
}

static inline int spi_pack_request(ulmk_msg_t *msg, uint32_t label,
				   const uint8_t *tx, uint32_t len)
{
	if (!len || len > SPI_IPC_MAX) {
		return ULMK_EINVAL;
	}
	*msg = (ulmk_msg_t){ .label = label, .words = { len } };
	if (tx) {
		spi_pack(&msg->words[2], tx, len);
	}
	return ULMK_OK;
}

static inline int spi_unpack_request(const ulmk_msg_t *msg, uint8_t *tx)
{
	uint32_t len = msg->words[0];

	if ((msg->label != SPI_MSG_XFER && msg->label != SPI_MSG_LOOP) ||
	    !len || len > SPI_IPC_MAX) {
		return ULMK_EINVAL;
	}
	spi_unpack(&msg->words[2], tx, len);
	return ULMK_OK;
}

static inline void spi_pack_reply(ulmk_msg_t *reply, int rc,
				  const uint8_t *rx, uint32_t len)
{
	*reply = (ulmk_msg_t){ .words = { (uint32_t)rc } };
	if (rc == ULMK_OK) {
		spi_pack(&reply->words[1], rx, len);
	}
}

static inline int spi_unpack_reply(const ulmk_msg_t *reply, uint8_t *rx,
				   uint32_t len)
{
	int rc = (int)(int32_t)reply->words[0];

	if (rc == ULMK_OK && rx) {
		spi_unpack(&reply->words[1], rx, len);
	}
	return rc;
}

#endif /* UL_SPI_INTERNAL_H */
