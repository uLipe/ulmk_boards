/* SPDX-License-Identifier: MIT */
/*
 * Only this server maps PORTs. Other drivers request pad mode and
 * digital I/O over IPC; a cached MMIO pointer is not a transferable map.
 */
#include <ulmk/microkernel.h>
#include <stdint.h>
#include "pinmux_internal.h"
#include "board_config.h"
#include "_tc27d.h"

#define PINMUX_STACK		1024u

ulmk_ep_t g_pinmux_eps[ULMK_BOARD_PINMUX_MAX]
	__attribute__((section(".user_bss")));

static ulmk_msg_t handle(uint64_t *mapped, const ulmk_msg_t *msg)
{
	pinmux_cfg_t cfg;
	int value;
	int rc;

	if (!pinmux_decode(msg, &cfg, &value)) {
		return pinmux_reply(ULMK_EINVAL, 0);
	}
	if (msg->label == PINMUX_MSG_CONFIG) {
		return pinmux_reply(pad_config(mapped, &cfg), 0);
	}
	rc = pad_io(mapped, &cfg, msg->label == PINMUX_MSG_SET, &value);
	return pinmux_reply(rc, rc == ULMK_OK && msg->label == PINMUX_MSG_GET && value);
}

static void pinmux_server(void *arg)
{
	ulmk_ep_t ep = (ulmk_ep_t)(uintptr_t)arg;
	ulmk_msg_t msg;
	ulmk_msg_t reply;
	ulmk_tid_t sender;
	uint64_t mapped = 0u;

	for (;;) {
		if (ulmk_ep_recv(ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		reply = handle(&mapped, &msg);
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

ulmk_tid_t pinmux_init(uint8_t n)
{
	ulmk_thread_attr_t attr = {0};
	ulmk_ep_t ep;
	ulmk_tid_t tid;

	if (n >= ULMK_BOARD_PINMUX_MAX || pinmux_started(n)) {
		return ULMK_TID_INVALID;
	}

	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}

	attr.name       = "pinmux";
	attr.entry      = pinmux_server;
	attr.arg        = (void *)(uintptr_t)ep;
	attr.priority   = 2u;
	attr.stack_size = PINMUX_STACK;
	attr.privilege  = ULMK_PRIV_DRIVER;
	attr.caps = ULMK_CAP_MAP_PERIPH;
	attr.resource_mask = PINMUX_RESOURCES;
	tid = ulmk_thread_create(&attr);
	if (tid == ULMK_TID_INVALID || (int32_t)tid == ULMK_EPERM) {
		ulmk_ep_destroy(ep);
		return ULMK_TID_INVALID;
	}
	g_pinmux_eps[n] = ep;
	return tid;
}
