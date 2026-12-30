/* SPDX-License-Identifier: MIT */
/*
 * can server — MultiCAN, shared TX/RX service request on INT0.
 *
 * Lite Kit pins (always muxed for later real-bus use):
 *   P20.8 TX / P20.7 RX → TLE9251, P20.6 #NEN driven low.
 *
 * Loopback: Node0 TX + Node1 RX, both LBM=1 on the internal MultiCAN
 * bus (Infineon MULTICAN_1 pattern).  A single node in LBM does not
 * self-ACK (LEC=3 / TXRQ stuck).
 * Without loopback: both MOs on Node0, LBM=0 (external bus + TLE9251).
 *
 * Clock (fCAN = fSPB) is programmed in board_init under EndInit.
 */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include <pinmux.h>
#include "can_internal.h"
#include "board_config.h"
#include "board_timer.h"

#define CAN_STACK		2048u
#define CAN_NOTIF_BIT		0u
#define CAN_TX_TIMEOUT_MS	20u
#define CAN_TICKS_PER_MS	(ULMK_BOARD_FSTM_HZ / 1000u)
#define CAN_SRPN		ULMK_BOARD_IRQ_CAN0
#define CAN_SRC			ULMK_BOARD_SRC_CAN0_INT0

#include "_tc27d.h"

struct can_inst {
	struct can_hw hw;
	struct can_board_cfg cfg;
	uint32_t bitrate;
	ulmk_ep_t ep;
	ulmk_notif_t irq_notif;
};

ulmk_ep_t g_can_eps[CAN_MAX] __attribute__((section(".user_bss")));
static struct can_inst g_args[CAN_MAX] __attribute__((section(".user_bss")));

static int send_frame(const struct can_inst *inst, const can_frame_t *f)
{
	uint32_t start;
	uint32_t elapsed_ms;
	uint32_t bits;
	bool sent;
	int rc;

	rc = prepare_tx(&inst->hw, f);
	if (rc != ULMK_OK) {
		return rc;
	}
	start = board_timer_now_ticks();
	request_tx(&inst->hw);

	for (;;) {
		elapsed_ms = (board_timer_now_ticks() - start) / CAN_TICKS_PER_MS;
		if (elapsed_ms >= CAN_TX_TIMEOUT_MS) {
			return ULMK_ETIMEOUT;
		}
		rc = ulmk_notif_wait_timeout(inst->irq_notif, 1u << CAN_NOTIF_BIT,
					     &bits, CAN_TX_TIMEOUT_MS - elapsed_ms);
		if (rc != ULMK_OK) {
			return rc;
		}
		rc = service_irq(&inst->hw, &sent);
		if (rc != ULMK_OK) {
			return rc;
		}
		if (sent) {
			return ULMK_OK;
		}
		/* ACK clears SRC.SRR, including a pulse arriving while masked. */
		if (tx_complete(&inst->hw)) {
			return service_irq(&inst->hw, NULL);
		}
	}
}

static int receive_frame(const struct can_inst *inst, can_frame_t *frame)
{
	uint32_t bits;
	int rc;

	while (!rx_available(&inst->hw)) {
		rc = ulmk_notif_wait(inst->irq_notif, 1u << CAN_NOTIF_BIT, &bits);
		if (rc != ULMK_OK) {
			return rc;
		}
		rc = service_irq(&inst->hw, NULL);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	if (rx_pending(&inst->hw)) {
		rc = service_irq(&inst->hw, NULL);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	return hw_rx_frame(&inst->hw, frame);
}

static int dispatch(const struct can_inst *inst, const ulmk_msg_t *msg,
		    ulmk_msg_t *reply)
{
	can_frame_t frame;
	int rc;

	switch (msg->label) {
	case CAN_MSG_SEND:
		rc = can_unpack_send(msg, &frame);
		if (rc != ULMK_OK) {
			return rc;
		}
		rc = send_frame(inst, &frame);
		if (rc != ULMK_OK) {
			can_pack_diag(reply, hw_diag(&inst->hw));
		}
		return rc;
	case CAN_MSG_RECV:
		rc = receive_frame(inst, &frame);
		if (rc == ULMK_OK) {
			can_pack_recv(reply, &frame);
		}
		return rc;
	default:
		return ULMK_EINVAL;
	}
}

static int start_controller(struct can_inst *inst)
{
	int rc;

	rc = map_controller(&inst->hw);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = board_timer_map_clock();
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = pinmux_can(&inst->cfg);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = hw_start(&inst->hw, &inst->cfg, inst->bitrate);
	return rc == ULMK_OK ? ulmk_irq_enable(CAN_SRPN) : rc;
}

static void can_server(void *arg)
{
	struct can_inst *inst = arg;
	ulmk_msg_t msg;
	ulmk_tid_t sender;
	bool ready = false;

	for (;;) {
		ulmk_msg_t reply = {0};
		int rc;

		if (ulmk_ep_recv(inst->ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		if (!ready) {
			rc = start_controller(inst);
			ready = rc == ULMK_OK;
		} else {
			rc = dispatch(inst, &msg, &reply);
		}
		can_pack_status(&reply, rc);
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

ulmk_tid_t can_init(uint8_t n, uint32_t bitrate, int loopback)
{
	ulmk_thread_attr_t attr = {0};
	ulmk_msg_t ready = {0};
	ulmk_ep_t ep;
	ulmk_tid_t tid;
	ulmk_notif_t notif;
	int ret;

	if (n >= CAN_MAX || g_can_eps[n] != ULMK_EP_INVALID || !pinmux_started(0u)) {
		return ULMK_TID_INVALID;
	}

	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	/* Bind-only IRQs cannot be detached; retain a successful bind on retry. */
	notif = g_args[n].irq_notif;
	if (notif == ULMK_NOTIF_INVALID) {
		notif = ulmk_notif_create();
		if (notif == ULMK_NOTIF_INVALID) {
			ulmk_ep_destroy(ep);
			return ULMK_TID_INVALID;
		}
		ret = ulmk_irq_bind_hw(CAN_SRPN, notif, CAN_NOTIF_BIT, CAN_SRC);
		if (ret != ULMK_OK) {
			ulmk_notif_destroy(notif);
			ulmk_ep_destroy(ep);
			return ULMK_TID_INVALID;
		}
	}

	g_args[n].cfg.tx_port = ULMK_BOARD_CAN_TX_PORT;
	g_args[n].cfg.tx_pin = ULMK_BOARD_CAN_TX_PIN;
	g_args[n].cfg.tx_alt = ULMK_BOARD_CAN_TX_ALT;
	g_args[n].cfg.rx_port = ULMK_BOARD_CAN_RX_PORT;
	g_args[n].cfg.rx_pin = ULMK_BOARD_CAN_RX_PIN;
	g_args[n].cfg.rx_alti = ULMK_BOARD_CAN_RX_ALTI;
	g_args[n].cfg.nen_port = ULMK_BOARD_CAN_NEN_PORT;
	g_args[n].cfg.nen_pin = ULMK_BOARD_CAN_NEN_PIN;
	g_args[n].cfg.loopback = loopback ? 1u : 0u;
	g_args[n].bitrate = bitrate ? bitrate : 500000u;
	g_args[n].ep = ep;
	g_args[n].irq_notif = notif;

	attr.name = "can";
	attr.entry = can_server;
	attr.arg = &g_args[n];
	attr.priority = 3u;
	attr.stack_size = CAN_STACK;
	attr.privilege = ULMK_PRIV_DRIVER;
	attr.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ;
	attr.resource_mask = ULMK_BOARD_RESOURCE(CAN) | ULMK_BOARD_RESOURCE(STM0);
	tid = ulmk_thread_create(&attr);
	if (tid != ULMK_TID_INVALID && tid != (ulmk_tid_t)ULMK_EPERM) {
		/* The first rendezvous is private to root until hardware is ready. */
		if (ulmk_ep_call(ep, &ready) == ULMK_OK &&
		    can_status(&ready, NULL) == ULMK_OK) {
			g_can_eps[n] = ep;
			return tid;
		}
		(void)ulmk_irq_disable(CAN_SRPN);
		(void)ulmk_thread_kill(tid);
	}
	(void)ulmk_ep_destroy(ep);
	return ULMK_TID_INVALID;
}
