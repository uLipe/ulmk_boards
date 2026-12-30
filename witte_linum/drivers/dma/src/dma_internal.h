/* SPDX-License-Identifier: MIT */
#ifndef DMA_INTERNAL_H
#define DMA_INTERNAL_H

#include <ulmk/microkernel.h>
#include <dma.h>
#include "drivers/_ipc_bytes.h"

#define DMA_MSG_OPEN		1u
#define DMA_MSG_CLOSE		2u
#define DMA_MSG_ARM		3u
#define DMA_MSG_WAIT		4u
#define DMA_MSG_LOAD		5u
#define DMA_LOAD_MAX		12u

#define DMA_DEFAULT_WAIT_MS	1000u

extern ulmk_ep_t g_dma_ep;

struct dma_request {
	uint32_t slot;
	uint32_t arg;
	uint32_t count;
};

static inline ulmk_msg_t dma_request(uint32_t op, uint32_t slot,
				     uint32_t arg, uint32_t count)
{
	/* Legacy ARM includes a fourth word; only WAIT starts a timeout. */
	uint32_t timeout = op == DMA_MSG_ARM ? DMA_DEFAULT_WAIT_MS : 0u;

	return (ulmk_msg_t){ .label = op, .words = { slot, arg, count, timeout } };
}

static inline struct dma_request dma_decode(const ulmk_msg_t *msg)
{
	return (struct dma_request){ msg->words[0], msg->words[1], msg->words[2] };
}

static inline void dma_set_status(ulmk_msg_t *msg, int rc)
{
	msg->words[0] = (uint32_t)rc;
}

static inline int dma_status(const ulmk_msg_t *msg)
{
	return (int32_t)msg->words[0];
}

_Static_assert(DMA_LOAD_MAX <= (ULMK_MSG_WORDS - 3u) * sizeof(uint32_t),
	       "LOAD exceeds IPC payload");
_Static_assert(DMA_XFER_MAX <= (ULMK_MSG_WORDS - 2u) * sizeof(uint32_t),
	       "WAIT exceeds IPC payload");

/* LOAD starts after slot, offset and length; WAIT replies reserve two words. */
static inline void dma_pack_load(ulmk_msg_t *msg, uint8_t slot, uint32_t off,
				 const uint8_t *data, uint32_t len)
{
	*msg = dma_request(DMA_MSG_LOAD, slot, off, len);
	ipc_pack_bytes(&msg->words[3], data, len);
}

static inline int dma_unpack_load(const ulmk_msg_t *msg, uint8_t *buf)
{
	uint32_t len = msg->words[2];
	uint32_t off = msg->words[1];

	if (!len || len > DMA_LOAD_MAX || off > DMA_XFER_MAX - len) {
		return ULMK_EINVAL;
	}
	ipc_unpack_bytes(&msg->words[3], buf + off, len);
	return ULMK_OK;
}

static inline void dma_pack_wait(ulmk_msg_t *reply, const uint8_t *data,
				 size_t len)
{
	ipc_pack_bytes(&reply->words[2], data, len);
}

static inline void dma_unpack_wait(const ulmk_msg_t *msg, uint8_t *data,
				   size_t len)
{
	if (len > DMA_XFER_MAX) {
		len = DMA_XFER_MAX;
	}
	ipc_unpack_bytes(&msg->words[2], data, len);
}

#endif /* DMA_INTERNAL_H */
