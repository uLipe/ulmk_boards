/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "_spi.h"

ulmk_ep_t g_spi_eps[ULMK_BOARD_SPI_MAX] = { 1u, 2u };
static ulmk_msg_t sent;
static ulmk_msg_t reply;
static ulmk_ep_t endpoint;
static int status;
static int transport;

int test_call(ulmk_ep_t ep, ulmk_msg_t *msg)
{
	uint8_t data[SPI_IPC_MAX];

	endpoint = ep;
	sent = *msg;
	assert(spi_unpack_request(msg, data) == ULMK_OK);
	spi_pack_reply(&reply, status, data, msg->words[0]);
	*msg = reply;
	return transport;
}

int main(void)
{
	uint8_t tx[16];
	uint8_t rx[17];
	uint32_t i;

	for (i = 0u; i < sizeof(tx); i++) {
		tx[i] = (uint8_t)(0x80u + i);
	}
	for (i = 1u; i <= sizeof(tx); i++) {
		memset(rx, 0x55, sizeof(rx));
		assert(spi_transfer(1u, tx, rx, i) == ULMK_OK);
		assert(endpoint == 2u && sent.label == 1u && sent.words[0] == i);
		assert(!sent.words[1] && !reply.label && !reply.words[5]);
		assert(!memcmp(rx, tx, i) && rx[i] == 0x55u);
	}
	assert(sent.words[2] == 0x83828180u && sent.words[5] == 0x8f8e8d8cu);
	assert(reply.words[1] == 0x83828180u && reply.words[4] == 0x8f8e8d8cu);
	assert(spi_loopback(0u, NULL, NULL, 16u) == ULMK_OK);
	assert(endpoint == 1u && sent.label == 2u);
	for (i = 2u; i < 6u; i++) {
		assert(sent.words[i] == 0u);
	}
	endpoint = 0u;
	assert(spi_transfer(2u, tx, rx, 1u) == ULMK_ESRCH);
	assert(spi_loopback(0u, tx, rx, 0u) == ULMK_EINVAL);
	assert(spi_transfer(0u, tx, rx, 17u) == ULMK_EINVAL && !endpoint);
	sent.words[0] = 17u;
	assert(spi_unpack_request(&sent, rx) == ULMK_EINVAL);
	sent.words[0] = 0u;
	assert(spi_unpack_request(&sent, rx) == ULMK_EINVAL);
	sent.words[0] = 1u;
	sent.label = 3u;
	assert(spi_unpack_request(&sent, rx) == ULMK_EINVAL);
	rx[0] = 0u;
	status = ULMK_ETIMEOUT;
	assert(spi_transfer(0u, tx, rx, 5u) == status && !rx[0]);
	assert(reply.words[1] == 0u && reply.words[2] == 0u);
	transport = ULMK_EPERM;
	assert(spi_loopback(1u, tx, rx, 1u) == transport && !rx[0]);
	puts("ESP32-P4 SPI: PASS");
	return 0;
}
