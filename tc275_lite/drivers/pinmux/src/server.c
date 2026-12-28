/* SPDX-License-Identifier: MIT */
/*
 * Only this server maps PORTs. Other drivers request pad mode and
 * digital I/O over IPC; a cached MMIO pointer is not a transferable map.
 */
#include <ulmk/microkernel.h>
#include <stdint.h>
#include "pinmux_internal.h"
#include "board_config.h"
#include "drivers/common/illd_port.h"
#include "Port/Std/IfxPort.h"

#define PINMUX_STACK		1024u

#ifndef ULMK_BOARD_PINMUX_MAX
#define ULMK_BOARD_PINMUX_MAX	1u
#endif

ulmk_ep_t g_pinmux_eps[ULMK_BOARD_PINMUX_MAX]
	__attribute__((section(".user_bss")));

static IfxPort_Mode resolve_mode(const pinmux_cfg_t *cfg)
{
	uint8_t alt = cfg->alt;
	int od = (cfg->flags & PINMUX_F_OPENDRAIN) != 0;

	if (cfg->dir == PINMUX_DIR_IN) {
		if (cfg->pull == PINMUX_PULL_UP)
			return IfxPort_Mode_inputPullUp;
		if (cfg->pull == PINMUX_PULL_DOWN)
			return IfxPort_Mode_inputPullDown;
		return IfxPort_Mode_inputNoPullDevice;
	}

	if (alt == PINMUX_ALT_GPIO) {
		return od ? IfxPort_Mode_outputOpenDrainGeneral
			  : IfxPort_Mode_outputPushPullGeneral;
	}
	if (od) {
		switch (alt) {
		case 1u: return IfxPort_Mode_outputOpenDrainAlt1;
		case 2u: return IfxPort_Mode_outputOpenDrainAlt2;
		case 3u: return IfxPort_Mode_outputOpenDrainAlt3;
		case 4u: return IfxPort_Mode_outputOpenDrainAlt4;
		case 5u: return IfxPort_Mode_outputOpenDrainAlt5;
		case 6u: return IfxPort_Mode_outputOpenDrainAlt6;
		default: return IfxPort_Mode_outputOpenDrainAlt7;
		}
	}
	switch (alt) {
	case 1u: return IfxPort_Mode_outputPushPullAlt1;
	case 2u: return IfxPort_Mode_outputPushPullAlt2;
	case 3u: return IfxPort_Mode_outputPushPullAlt3;
	case 4u: return IfxPort_Mode_outputPushPullAlt4;
	case 5u: return IfxPort_Mode_outputPushPullAlt5;
	case 6u: return IfxPort_Mode_outputPushPullAlt6;
	default: return IfxPort_Mode_outputPushPullAlt7;
	}
}

static void pinmux_server(void *arg)
{
	ulmk_ep_t ep = (ulmk_ep_t)(uintptr_t)arg;
	ulmk_msg_t msg;
	ulmk_msg_t reply = {0};
	ulmk_tid_t sender;
	pinmux_cfg_t cfg;
	Ifx_P *mod;
	uint64_t mapped = 0u;

	for (;;) {
		if (ulmk_ep_recv(ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		cfg.port = (uint8_t)(msg.words[0] >> 8);
		cfg.pin = (uint8_t)msg.words[0];
		mod = cfg.pin < 16u ? illd_port_map(cfg.port, &mapped) : NULL;
		reply.words[0] = ULMK_OK;
		reply.words[1] = 0u;
		if (!mod) {
			reply.words[0] = (uint32_t)ULMK_EINVAL;
		} else if (msg.label == PINMUX_MSG_CONFIG) {
			cfg.dir   = (uint8_t)msg.words[1];
			cfg.pull  = (uint8_t)msg.words[2];
			cfg.alt   = (uint8_t)(msg.words[3] & 0xFFu);
			cfg.flags = (uint8_t)((msg.words[3] >> 8) & 0xFFu);
			illd_port_set_mode(mod, cfg.pin, resolve_mode(&cfg));
		} else if (msg.label == PINMUX_MSG_SET) {
			if (msg.words[1]) {
				IfxPort_setPinHigh(mod, cfg.pin);
			} else {
				IfxPort_setPinLow(mod, cfg.pin);
			}
		} else if (msg.label == PINMUX_MSG_GET) {
			reply.words[1] = IfxPort_getPinState(mod, cfg.pin) ? 1u : 0u;
		} else {
			reply.words[0] = (uint32_t)ULMK_EINVAL;
		}
		ulmk_ep_reply(sender, &reply);
	}
}

ulmk_tid_t pinmux_init(uint8_t n)
{
	ulmk_thread_attr_t attr = {0};
	ulmk_ep_t ep;
	ulmk_tid_t tid;

	if (n >= ULMK_BOARD_PINMUX_MAX)
		return ULMK_TID_INVALID;
	if (g_pinmux_eps[n] != ULMK_EP_INVALID)
		return ULMK_TID_INVALID;

	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID)
		return ULMK_TID_INVALID;

	attr.name       = "pinmux";
	attr.entry      = pinmux_server;
	attr.arg        = (void *)(uintptr_t)ep;
	attr.priority   = 2u;
	attr.stack_size = PINMUX_STACK;
	attr.privilege  = ULMK_PRIV_DRIVER;
	attr.caps = ULMK_CAP_MAP_PERIPH;
	attr.resource_mask = ILLD_PORT_MASK;
	tid = ulmk_thread_create(&attr);
	if (tid == ULMK_TID_INVALID) {
		ulmk_ep_destroy(ep);
		return ULMK_TID_INVALID;
	}
	g_pinmux_eps[n] = ep;
	return tid;
}
