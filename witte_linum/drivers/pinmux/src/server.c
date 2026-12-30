/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "_hardware.h"
#include "pinmux_internal.h"
#include "../../common/_scalar.h"
#include "board_config.h"

#define PINMUX_STACK		1024u

ulmk_ep_t g_pinmux_eps[ULMK_BOARD_PINMUX_MAX];

static void pinmux_server(void *arg)
{
	ulmk_ep_t ep = (ulmk_ep_t)(uintptr_t)arg;
	ulmk_msg_t msg;
	ulmk_msg_t reply;
	ulmk_tid_t sender;
	pinmux_cfg_t cfg;
	int rc;

	for (;;) {
		if (ulmk_ep_recv(ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		rc = pinmux_unpack(&msg, &cfg);
		if (rc == ULMK_OK) {
			rc = pinmux_apply(&cfg);
		}
		reply = scalar_reply(rc, 0u);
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

	if (n >= ULMK_BOARD_PINMUX_MAX || g_pinmux_eps[n] != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}

	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}

	attr.name       = "pinmux";
	attr.entry      = pinmux_server;
	attr.arg        = (void *)(uintptr_t)ep;
	attr.priority   = 1u;
	attr.stack_size = PINMUX_STACK;
	attr.privilege  = ULMK_PRIV_DRIVER;
	attr.caps = ULMK_CAP_MAP_PERIPH;
	attr.resource_mask = ULMK_BOARD_RESOURCE(GPIO);

	tid = ulmk_thread_create(&attr);
	if (tid == ULMK_TID_INVALID || (int32_t)tid == ULMK_EPERM) {
		ulmk_ep_destroy(ep);
		return ULMK_TID_INVALID;
	}
	g_pinmux_eps[n] = ep;
	return tid;
}
