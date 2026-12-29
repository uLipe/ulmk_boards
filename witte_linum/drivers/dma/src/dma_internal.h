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

#define DMA_JOB_ARM		1u
#define DMA_JOB_WAIT		2u

#define DMA_NOTIF_TC		0u
#define DMA_NOTIF_JOB		0u
#define DMA_NOTIF_ARMED		0u
#define DMA_NOTIF_DONE		1u

#define DMA_CR_EN		(1u << 0)
#define DMA_CR_TCIE		(1u << 4)
#define DMA_CR_MINC		(1u << 10)
#define DMA_CR_DIR_M2P		(1u << 6)
#define DMA_CR_PSIZE_16		(1u << 11)
#define DMA_CR_MSIZE_16		(1u << 13)

extern ulmk_ep_t g_dma_ep;

_Static_assert(DMA_LOAD_MAX <= (ULMK_MSG_WORDS - 3u) * sizeof(uint32_t),
	       "LOAD exceeds IPC payload");
_Static_assert(DMA_XFER_MAX <= (ULMK_MSG_WORDS - 2u) * sizeof(uint32_t),
	       "WAIT exceeds IPC payload");

/* LOAD starts after slot, offset and length; WAIT replies reserve two words. */
static inline void dma_pack_load(ulmk_msg_t *msg, uint8_t slot, uint32_t off,
				 const uint8_t *data, uint32_t len)
{
	*msg = (ulmk_msg_t){ .label = DMA_MSG_LOAD, .words = { slot, off, len } };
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
