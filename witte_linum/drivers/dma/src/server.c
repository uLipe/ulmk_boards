/* SPDX-License-Identifier: MIT */
#include <dma/_protocol.h>

ulmk_ep_t g_dma_ep __attribute__((section(".user_bss")));
static ulmk_tid_t server_tid __attribute__((section(".user_bss")));
static ulmk_ep_t startup_ep __attribute__((section(".user_bss")));

ulmk_tid_t dma_init(void)
{
	ulmk_thread_attr_t attr = {
		.name = "dma", .entry = dma_server, .priority = 2u,
		.stack_size = 2048u, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
		.resource_mask = ULMK_BOARD_RESOURCE(DMA1) | ULMK_BOARD_RESOURCE(DMAMUX1),
	};
	ulmk_msg_t msg = { .label = DMA_MSG_START };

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
