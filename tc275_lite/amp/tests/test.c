/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../_protocol.h"

static _Alignas(AMP_ALIGNMENT) uint8_t ring[8192];

static void check_handshake(struct amp_link *host, struct amp_link *cpu2)
{
	struct amp_message msg = { .type = AMP_HELLO, .session = 1, .op = 1 };

	assert(gate_accept(cpu2, &msg) == AMP_PROTOCOL && !cpu2->tx);
	msg.op = 0;
	assert(gate_accept(cpu2, &msg) == AMP_OK && cpu2->tx == 2);
	assert(amp_recv(host, &msg) == AMP_OK);
	assert(msg.type == AMP_OFFER && msg.op == 1 && msg.count == 1);
	assert(msg.words[0] == UINT32_MAX);
	assert(amp_recv(host, &msg) == AMP_OK);
	assert(msg.type == AMP_READY && !msg.op && !msg.count && !msg.words[0]);
	assert(amp_recv(host, &msg) == AMP_EMPTY);
}

static void check_event(struct amp_link *host, struct amp_link *cpu2)
{
	const uint8_t wire[64] = {
		[0] = 1, [4] = 6, [8] = 1, [24] = 30, [28] = 6,
		[36] = 0, 1, [40] = 0xfe, 0xff, 0xff, 0xff, [44] = 0, 1,
		[48] = 2, [52] = 3, [56] = 0x78, 0x56, 0x34, 0x12
	};
	const struct amp_stream_stats stats = {
		.blocks = 256, .sequence_gaps = 2, .deadline_misses = 3,
		.max_publish_ticks = 0x12345678
	};
	struct stream_report report;
	struct amp_message msg = stream_event(1, 256, (uint32_t)-2, &stats);

	assert(amp_send(cpu2, &msg) == AMP_OK);
	assert(!memcmp(host->to_driver.frames + 2 * AMP_FRAME_SIZE, wire, sizeof(wire)));
	assert(amp_recv(host, &msg) == AMP_OK);
	assert(stream_decode(&msg, 256, (uint32_t)-2, &report) == AMP_OK);
	assert(report.gaps == 2 && report.missed == 3 && report.max_release == 0x12345678);
	assert(stream_decode(&msg, 255, (uint32_t)-2, &report) == AMP_PROTOCOL);
	assert(stream_decode(&msg, 256, 0, &report) == AMP_PROTOCOL);
	msg.words[2]--;
	assert(stream_decode(&msg, 256, (uint32_t)-2, &report) == AMP_PROTOCOL);
	msg.words[2]++;
	msg.count--;
	assert(stream_decode(&msg, 256, (uint32_t)-2, &report) == AMP_PROTOCOL);
}

int main(void)
{
	struct amp_link host;
	struct amp_link cpu2;

	assert(amp_link_init(&host, ring, sizeof(ring), 4, 1, NULL) == AMP_OK);
	assert(amp_link_join(&cpu2, ring, sizeof(ring), NULL) == AMP_OK);
	check_handshake(&host, &cpu2);
	check_event(&host, &cpu2);
	puts("TC275 AMP event and handshake PASS");
	return 0;
}
