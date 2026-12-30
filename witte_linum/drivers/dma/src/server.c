/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "dma_internal.h"
#include "_hardware.h"

#define DMA_CACHE_LINE	32u
#define DMA_START	0u

struct dma_slot {
	/* Invalidation must not discard another slot or the channel metadata. */
	_Alignas(DMA_CACHE_LINE) uint8_t buf[DMA_CACHE_LINE];
	ulmk_tid_t owner;
	uint32_t flags;
	uint32_t loaded;
	uint32_t armed;
	bool open;
};

_Static_assert(DMA_XFER_MAX <= DMA_CACHE_LINE, "DMA buffer too small");

ulmk_ep_t g_dma_ep __attribute__((section(".user_bss")));
static struct dma_slot slots[DMA_MAX_SLOTS] __attribute__((section(".user_bss")));
static ulmk_tid_t server_tid __attribute__((section(".user_bss")));
static ulmk_ep_t startup_ep __attribute__((section(".user_bss")));

static int load(struct dma_slot *s, const ulmk_msg_t *msg, ulmk_tid_t sender)
{
	struct dma_request req = dma_decode(msg);
	uint32_t offset = req.arg;
	int ret;

	if (!(s->flags & DMA_FLAG_DIR_M2P) || (offset && offset != s->loaded)) {
		return ULMK_EINVAL;
	}
	ret = dma_unpack_load(msg, s->buf);
	if (ret == ULMK_OK) {
		s->owner = sender;
		s->loaded = offset + req.count;
	}
	return ret;
}

static int arm(struct dma_slot *s, const struct dma_request *req, ulmk_tid_t sender)
{
	uint32_t len = req->count;
	int ret;

	if (!len || len > DMA_XFER_MAX ||
	    ((s->flags & DMA_FLAG_MSIZE_16) && len != sizeof(uint16_t))) {
		return ULMK_EINVAL;
	}
	if (s->flags & DMA_FLAG_DIR_M2P) {
		if (s->loaded != len) {
			return ULMK_EINVAL;
		}
		ret = ulmk_dcache_clean(s->buf, sizeof(s->buf));
	} else {
		ret = ulmk_dcache_invalidate(s->buf, sizeof(s->buf));
	}
	if (ret == ULMK_OK) {
		ret = dma_hw_arm(req->slot, req->arg, s->buf, len);
	}
	s->loaded = 0u;
	if (ret == ULMK_OK) {
		s->owner = sender;
		s->armed = len;
	} else {
		s->owner = ULMK_TID_INVALID;
	}
	return ret;
}

static int join(struct dma_slot *s, const struct dma_request *req, ulmk_msg_t *reply)
{
	uint32_t timeout_ms = req->arg;
	uint32_t len = req->count;
	int ret;

	if (!s->armed || len > s->armed || (len && (s->flags & DMA_FLAG_DIR_M2P))) {
		return ULMK_EINVAL;
	}
	/* IRQ bits latch from ARM onward. Only WAIT starts the caller's budget. */
	ret = dma_hw_wait(req->slot, timeout_ms ? timeout_ms : DMA_DEFAULT_WAIT_MS);
	s->armed = 0u;
	s->owner = ULMK_TID_INVALID;
	if (ret == ULMK_OK && len) {
		ret = ulmk_dcache_invalidate(s->buf, sizeof(s->buf));
		if (ret == ULMK_OK) {
			dma_pack_wait(reply, s->buf, len);
		}
	}
	return ret;
}

static int dma_dispatch(const ulmk_msg_t *msg, ulmk_tid_t sender, ulmk_msg_t *reply)
{
	struct dma_request req = dma_decode(msg);
	uint32_t slot = req.slot;
	struct dma_slot *s;
	int ret;

	if (!g_dma_ep) {
		return msg->label == DMA_START ? dma_hw_prepare() : ULMK_ESRCH;
	}
	if (slot >= DMA_MAX_SLOTS) {
		return ULMK_EINVAL;
	}
	s = &slots[slot];
	if (msg->label == DMA_MSG_OPEN) {
		if (s->open) {
			return ULMK_ENOSPC;
		}
		ret = dma_hw_validate(slot, req.arg, req.count);
		if (ret == ULMK_OK) {
			s->flags = req.count;
			s->open = true;
		}
		return ret;
	}
	if (!s->open) {
		return ULMK_EINVAL;
	}
	/* OPEN may come from root; the peripheral server owns LOAD through WAIT. */
	if (s->owner && s->owner != sender) {
		return ULMK_EPERM;
	}
	if (msg->label == DMA_MSG_LOAD || msg->label == DMA_MSG_ARM) {
		if (s->armed) {
			return ULMK_EINVAL;
		}
		if (!dma_hw_buffer_free(slot)) {
			return ULMK_ECANCELED;
		}
	}
	switch (msg->label) {
	case DMA_MSG_CLOSE:
		if (s->armed) {
			return ULMK_EINVAL;
		}
		s->open = false;
		s->owner = ULMK_TID_INVALID;
		s->loaded = 0u;
		return ULMK_OK;
	case DMA_MSG_LOAD:
		return load(s, msg, sender);
	case DMA_MSG_ARM:
		return arm(s, &req, sender);
	case DMA_MSG_WAIT:
		return join(s, &req, reply);
	default:
		return ULMK_EINVAL;
	}
}

static void dma_server(void *arg)
{
	ulmk_ep_t ep = (ulmk_ep_t)arg;
	ulmk_msg_t msg;
	ulmk_tid_t sender;

	for (;;) {
		ulmk_msg_t reply = {0};

		if (ulmk_ep_recv(ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		dma_set_status(&reply, dma_dispatch(&msg, sender, &reply));
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

ulmk_tid_t dma_init(void)
{
	ulmk_thread_attr_t attr = {
		.name = "dma", .entry = dma_server, .priority = 2u,
		.stack_size = 2048u, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
		.resource_mask = ULMK_BOARD_RESOURCE(DMA1) | ULMK_BOARD_RESOURCE(DMAMUX1),
	};
	ulmk_msg_t msg = { .label = DMA_START };

	if (g_dma_ep) {
		return server_tid;
	}
	if (!startup_ep) {
		startup_ep = ulmk_ep_create();
		if (!startup_ep) {
			return ULMK_TID_INVALID;
		}
	}
	if (!server_tid) {
		attr.arg = (void *)startup_ep;
		server_tid = ulmk_thread_create(&attr);
		if (!server_tid || server_tid == (ulmk_tid_t)(uint32_t)ULMK_EPERM) {
			server_tid = ULMK_TID_INVALID;
			if (ulmk_ep_destroy(startup_ep) == ULMK_OK) {
				startup_ep = ULMK_EP_INVALID;
			}
			return ULMK_TID_INVALID;
		}
	}
	/* Retry preparation in the same mapping context; publish only on success. */
	if (ulmk_ep_call(startup_ep, &msg) != ULMK_OK || dma_status(&msg) != ULMK_OK) {
		return ULMK_TID_INVALID;
	}
	g_dma_ep = startup_ep;
	return server_tid;
}
