/* SPDX-License-Identifier: MIT */
#include "_gate.h"

static struct amp_link link;
static struct amp_stream stream;
static uint32_t pulses;
static bool ready;

void cpu2_online(void)
{
	GATE_TRACE = 1;
	__asm__ volatile("dsync" ::: "memory");
}

static int handle(struct amp_message *msg)
{
	const struct amp_stream_config profile = stream_profile();
	int rc;

	if (!ready) {
		rc = gate_accept(&link, msg);
		ready = rc == AMP_OK;
		return rc;
	} else if (msg->type == AMP_REQUEST) {
		msg->type = AMP_REPLY;
		msg->status = msg->service || msg->op >= 32 ? AMP_DENIED : AMP_OK;
		if (msg->status != AMP_OK) {
			msg->count = 0;
		} else if (msg->op == STREAM_OP && !msg->count) {
			msg->status = stream.base ? AMP_BUSY :
				amp_stream_join(&stream, link.base + STREAM_OFFSET,
						STREAM_BYTES, link.session, &profile, NULL);
		}
	} else {
		return AMP_PROTOCOL;
	}
	return amp_send(&link, msg);
}

static int consume(void)
{
	struct amp_stream_block block;
	struct amp_message event;
	int32_t sum = 0;
	uint32_t i;
	int rc;

	rc = amp_stream_take(&stream, &block);
	if (rc != AMP_OK) {
		return rc;
	}
	for (i = 0; i < STREAM_BLOCK; i += 2u) {
		sum += (int16_t)(block.data[i] | ((uint16_t)block.data[i + 1] << 8));
	}
	rc = amp_stream_release(&stream, &block, STM2_TIM0);
	if (rc != AMP_OK) {
		return rc;
	}
	event = stream_event(link.session, block.sequence, (uint32_t)sum, &stream.stats);
	return amp_send(&link, &event);
}

/*
 * One outstanding request. Hardware clears SRR on interrupt acceptance.
 * Coalesce returned TX credit and all response frames into one pulse.
 */
void cpu2_doorbell(void)
{
	struct amp_message msg;
	int rc;

	__asm__ volatile("dsync" ::: "memory");
	if (pulses < GATE_PULSES) {
		GATE_PROBE = ++pulses;
		ulmk_board_irq_kick();
		return;
	}
	if (!link.base) {
		rc = amp_link_join(&link, (void *)AMP_PEER_0_SHARED_REMOTE_BASE,
				   STREAM_OFFSET, NULL);
		if (rc != AMP_OK || link.depth != GATE_DEPTH) {
			GATE_TRACE = 2;
			return;
		}
	}
	if (stream.base && stream.stats.blocks < STREAM_ROUNDS) {
		rc = consume();
	} else {
		rc = amp_recv(&link, &msg);
		if (rc == AMP_EMPTY) {
			return;
		}
		if (rc == AMP_OK) {
			rc = handle(&msg);
		}
	}
	GATE_TRACE = rc == AMP_OK ? 3u : (uint32_t)rc;
	ulmk_board_irq_kick();
}
