/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <dma/_protocol.h>
#include <i2c.h>
#include <i2c/server.c>

ulmk_ep_t g_dma_ep = 2u;
static struct i2c_bus bus = { .max_bytes = 16u };
static ulmk_msg_t request;
static ulmk_msg_t jobs[8];
static unsigned int count;
static uint8_t tx[DMA_XFER_MAX];
static int wait_result;

int i2c_hw_init(struct i2c_bus *instance)
{
	(void)instance;
	abort();
}

/* Codec-only fixture: the actual LL/IRQ sequences run in tests/portable. */
int i2c_hw_phase(struct i2c_bus *instance, uint8_t addr7, uint8_t *data,
		 uint8_t len, bool read)
{
	uint8_t slot = read ? ULMK_BOARD_DMA_SLOT_I2C_RX : ULMK_BOARD_DMA_SLOT_I2C_TX;
	int rc;

	assert(instance == &bus && addr7 == 0x38u);
	if (!len) {
		return ULMK_OK;
	}
	rc = dma_arm(slot, read ? 0x1024u : 0x1028u, read ? NULL : data, len);
	if (rc == ULMK_OK) {
		rc = dma_wait(slot, read ? data : NULL, read ? len : 0u, 500u);
	}
	return rc;
}

int i2c_hw_write_read(struct i2c_bus *instance, uint8_t addr7, uint8_t *data,
		      uint8_t wlen, uint8_t rlen)
{
	/* The native touch codec must keep using the original STOP-separated ABI. */
	(void)instance;
	(void)addr7;
	(void)data;
	(void)wlen;
	(void)rlen;
	abort();
}

static int dma_call_mock(ulmk_msg_t *msg)
{
	static const uint8_t rx[16] = {
		0x80, 0x81, 0x82, 0x83, [12] = 0xcc, 0xdd, 0xee, 0xff
	};
	bool read = msg->words[0] == ULMK_BOARD_DMA_SLOT_I2C_RX;
	uint32_t len = msg->words[2];
	ulmk_msg_t reply = {0};

	assert(count < sizeof(jobs) / sizeof(jobs[0]));
	jobs[count++] = *msg;
	switch (msg->label) {
	case 5u:
		assert(!read && dma_unpack_load(msg, tx) == ULMK_OK);
		break;
	case 3u:
		assert(msg->words[1] == (read ? 0x1024u : 0x1028u));
		assert(msg->words[3] == 1000u);
		break;
	case 4u:
		assert(count >= 2u && jobs[count - 2u].label == 3u);
		assert(msg->words[1] == 500u);
		assert(len == (read ? jobs[count - 2u].words[2] : 0u));
		reply.words[0] = (uint32_t)wait_result;
		assert(len <= sizeof(rx));
		dma_pack_wait(&reply, rx, len);
		if (len == sizeof(rx)) {
			assert(reply.words[2] == 0x83828180u);
			assert(reply.words[5] == 0xffeeddccu);
		}
		break;
	default:
		abort();
	}
	*msg = reply;
	return ULMK_OK;
}

int test_call(ulmk_ep_t ep, ulmk_msg_t *msg)
{
	ulmk_msg_t reply;

	if (ep == g_dma_ep) {
		return dma_call_mock(msg);
	}
	assert(ep == g_i2c_eps[0]);
	request = *msg;
	dispatch(&bus, &request, &reply);
	assert(!reply.label && !reply.words[1]);
	assert((int32_t)reply.words[0] == wait_result);
	if (request.label == 3u && !wait_result) {
		assert(reply.words[2] == 0x83828180u && reply.words[5] == 0xffeeddccu);
	}
	*msg = reply;
	return ULMK_OK;
}

static void test_write(void)
{
	uint8_t data[16];
	uint32_t i;

	assert(i2c_probe(0u, 0xb8u) == ULMK_OK && !count);
	assert(request.label == 4u && request.words[0] == 0x38u);
	for (i = 0u; i < sizeof(data); i++) {
		data[i] = (uint8_t)(i + 0x80u);
	}
	assert(i2c_write(0u, 0x38u, data, 16u) == ULMK_OK && count == 4u);
	assert(request.label == 1u && request.words[1] == 16u);
	assert(request.words[2] == 0x83828180u && request.words[5] == 0x8f8e8d8cu);
	assert(jobs[0].words[1] == 0u && jobs[0].words[2] == 12u);
	assert(jobs[0].words[3] == 0x83828180u && jobs[0].words[5] == 0x8b8a8988u);
	assert(jobs[1].words[1] == 12u && jobs[1].words[2] == 4u);
	assert(jobs[1].words[3] == 0x8f8e8d8cu && !jobs[1].words[4]);
	assert(!memcmp(tx, data, sizeof(data)));
	assert(i2c_write(0u, 0x38u, NULL, 16u) == ULMK_OK);
	for (i = 0u; i < sizeof(tx); i++) {
		assert(!tx[i]);
	}
}

static void test_read(void)
{
	uint8_t data[17] = { 1u, 2u, 3u, 4u };

	count = 0u;
	data[16] = 0x55u;
	assert(i2c_writeread(0u, 0x38u, data, 4u, data, 16u) == ULMK_OK);
	assert(request.label == 3u && request.words[1] == 0x1004u);
	assert(request.words[2] == 0x04030201u && !request.words[3]);
	assert(count == 5u && jobs[2].label == 4u && jobs[3].label == 3u);
	assert(tx[0] == 1u && tx[3] == 4u);
	assert(data[0] == 0x80u && data[3] == 0x83u && data[15] == 0xffu);
	assert(data[16] == 0x55u);
	assert(i2c_read(0u, 0x38u, data, 1u) == ULMK_OK && count == 7u);
	assert(request.label == 2u && request.words[1] == 1u);

	count = 0u;
	data[0] = 0x55u;
	wait_result = ULMK_ESRCH;
	assert(i2c_writeread(0u, 0x38u, data, 1u, data, 1u) == ULMK_ESRCH);
	assert(count == 3u && data[0] == 0x55u);
	wait_result = ULMK_ETIMEOUT;
	assert(i2c_read(0u, 0x38u, data, 1u) == ULMK_ETIMEOUT && data[0] == 0x55u);
}

static void test_invalid(void)
{
	ulmk_msg_t msg = { .label = 3u, .words = { 0x38u, 0x0105u } };
	ulmk_msg_t reply;
	struct i2c_request req;

	count = 0u;
	dispatch(&bus, &msg, &reply);
	assert((int32_t)reply.words[0] == ULMK_EINVAL && !reply.words[2] && !count);
	msg.words[1] = 0x0100u;
	assert(i2c_unpack_request(&msg, &req) == ULMK_EINVAL);
	msg.words[1] = 0x1101u;
	assert(i2c_unpack_request(&msg, &req) == ULMK_EINVAL);
	msg.words[1] = 0x10101u;
	assert(i2c_unpack_request(&msg, &req) == ULMK_EINVAL);
	msg.label = 0u;
	assert(i2c_unpack_request(&msg, &req) == ULMK_EINVAL);
	assert(i2c_write(0u, 0u, tx, 17u) == ULMK_EINVAL);
	assert(i2c_read(0u, 0u, tx, 0u) == ULMK_EINVAL);
	assert(i2c_writeread(0u, 0u, tx, 5u, tx, 1u) == ULMK_EINVAL);
	msg = (ulmk_msg_t){ .label = 5u, .words = { 1u, 0u, 13u } };
	assert(dma_unpack_load(&msg, tx) == ULMK_EINVAL);
	msg.words[2] = 1u;
	msg.words[1] = UINT32_MAX;
	assert(dma_unpack_load(&msg, tx) == ULMK_EINVAL);
}

int main(void)
{
	g_i2c_eps[0] = 1u;
	test_write();
	test_read();
	test_invalid();
	puts("Witte I2C/DMA: PASS");
	return 0;
}
