/* SPDX-License-Identifier: MIT */
#ifndef UL_TC275_AMP_PROTOCOL_H
#define UL_TC275_AMP_PROTOCOL_H

#include <amp_stream.h>

#define STREAM_OP	30u

_Static_assert(AMP_WORDS == 6u, "TC275 event payload changed");

struct stream_report {
	uint32_t gaps;
	uint32_t missed;
	uint32_t max_release;
};

/* Both remotes publish OFFER then READY before their single doorbell. */
static inline int gate_accept(struct amp_link *link, struct amp_message *msg)
{
	int rc;

	if (msg->type != AMP_HELLO || msg->slot || msg->seq || msg->service ||
	    msg->op || msg->count || msg->status) {
		return AMP_PROTOCOL;
	}
	msg->type = AMP_OFFER;
	msg->op = 1;
	msg->count = 1;
	msg->words[0] = UINT32_MAX;
	rc = amp_send(link, msg);
	if (rc != AMP_OK) {
		return rc;
	}
	msg->type = AMP_READY;
	msg->op = 0;
	msg->count = 0;
	return amp_send(link, msg);
}

static inline struct amp_message stream_event(uint32_t session, uint32_t seq,
					      uint32_t sum, const struct amp_stream_stats *stats)
{
	return (struct amp_message){
		.type = AMP_EVENT, .session = session, .op = STREAM_OP, .count = AMP_WORDS,
		.words = { seq, sum, stats->blocks, stats->sequence_gaps,
			   stats->deadline_misses, stats->max_publish_ticks }
	};
}

static inline int stream_decode(const struct amp_message *msg, uint32_t seq,
				uint32_t sum, struct stream_report *report)
{
	if (msg->type != AMP_EVENT || msg->service || msg->op != STREAM_OP ||
	    msg->status || msg->count != AMP_WORDS || msg->slot || msg->seq ||
	    msg->words[0] != seq || msg->words[1] != sum || msg->words[2] != seq) {
		return AMP_PROTOCOL;
	}
	report->gaps = msg->words[3];
	report->missed = msg->words[4];
	report->max_release = msg->words[5];
	return AMP_OK;
}

#endif
