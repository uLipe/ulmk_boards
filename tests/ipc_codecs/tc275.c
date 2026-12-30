/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <i2c.h>
#include <i2c/_protocol.h>
#include "can_internal.h"

ulmk_ep_t g_can_eps[CAN_MAX] = { 1u };
ulmk_ep_t g_i2c_eps[I2C_MAX] = { 2u };

static const can_frame_t sample = {
	.id = 0x321u, .dlc = 8u,
	.data = { 0x01, 0x23, 0x45, 0x80, 0x89, 0xab, 0xcd, 0xff }
};
static ulmk_msg_t sent[2];
static unsigned int calls;
static int status;
static int transport;

int test_call(ulmk_ep_t ep, ulmk_msg_t *msg)
{
	uint32_t label = msg->label;

	assert(calls < 2u);
	sent[calls++] = *msg;
	*msg = (ulmk_msg_t){ .words = { (uint32_t)status } };
	if (ep == 1u) {
		if (label == 1u) {
			msg->words[1] = 0x12345678u;
		} else {
			can_pack_recv(msg, &sample);
		}
	} else {
		assert(ep == 2u);
		if (label == 2u) {
			msg->words[2] = 0x80452301u;
			msg->words[3] = 0xffcdab89u;
		}
	}
	return transport;
}

static void test_can(void)
{
	can_frame_t frame;
	ulmk_msg_t msg;

	status = ULMK_ETIMEOUT;
	assert(can_send(0u, &sample) == ULMK_ETIMEOUT);
	assert(can_last_diag() == 0x12345678u);
	msg = sent[0];
	assert(msg.label == 1u && msg.words[0] == 0x321u && msg.words[1] == 8u);
	assert(msg.words[2] == 0x80452301u && msg.words[3] == 0xffcdab89u);
	assert(can_unpack_send(&msg, &frame) == ULMK_OK);
	assert(frame.id == sample.id && frame.dlc == 8u);
	assert(!memcmp(frame.data, sample.data, 8u));
	msg.words[1] = 9u;
	assert(can_unpack_send(&msg, &frame) == ULMK_EINVAL);
	msg.words[1] = 256u;
	assert(can_unpack_send(&msg, &frame) == ULMK_EINVAL);
	frame.dlc = 9u;
	assert(can_send(0u, &frame) == ULMK_EINVAL && calls == 1u);

	status = ULMK_OK;
	can_pack_recv(&msg, &sample);
	assert(msg.words[1] == 0x00080321u);
	memset(&frame, 0, sizeof(frame));
	assert(can_recv(0u, &frame) == ULMK_OK && sent[1].label == 2u);
	assert(frame.id == sample.id && frame.dlc == 8u);
	assert(!memcmp(frame.data, sample.data, 8u));
	calls = 0u;
	transport = ULMK_EPERM;
	frame.id = 0u;
	assert(can_recv(0u, &frame) == ULMK_EPERM && frame.id == 0u);
	transport = ULMK_OK;
}

static void test_i2c(void)
{
	uint8_t rx[8] = {0};

	calls = 0u;
	status = ULMK_OK;
	assert(i2c_probe(0u, 0xd2u) == 0);
	assert(sent[0].label == 4u && sent[0].words[0] == 0x52u);
	assert(sent[0].words[1] == 0u && sent[0].words[2] == 0u);
	assert(i2c_write(0u, 0u, sample.data, 9u) == ULMK_EINVAL);
	assert(i2c_read(0u, 0u, rx, 9u) == ULMK_EINVAL && calls == 1u);
	assert(i2c_write(0u, 0x52u, NULL, 8u) == 8);
	assert(sent[1].label == 1u && sent[1].words[1] == 8u);
	assert(!sent[1].words[2] && !sent[1].words[3]);
	calls = 0u;
	assert(i2c_writeread(0u, 0x52u, sample.data, 8u, rx, 8u) == 8);
	assert(calls == 2u && sent[0].label == 1u && sent[1].label == 2u);
	assert(sent[0].words[2] == 0x80452301u && sent[0].words[3] == 0xffcdab89u);
	assert(sent[1].words[1] == 8u && sent[1].words[2] == 0u);
	assert(!memcmp(rx, sample.data, 8u));
	calls = 0u;
	rx[0] = 0u;
	status = 8;
	assert(i2c_read(0u, 0u, rx, 8u) == ULMK_EINVAL && !rx[0]);
	assert(i2c_read(0u, 0u, rx, 1u) == ULMK_EINVAL && !rx[0]);
	calls = 0u;
	status = ULMK_ESRCH;
	assert(i2c_writeread(0u, 0u, NULL, 0u, rx, 4u) == ULMK_ESRCH);
	assert(calls == 1u && sent[0].label == 4u && !rx[0]);
}

int main(void)
{
	test_can();
	test_i2c();
	puts("TC275 CAN/I2C: PASS");
	return 0;
}
