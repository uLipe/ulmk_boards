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
#ifdef ULMK_USERSPACE_DRIVERS
#include <ulmk/can.h>
#include <ulmk/driver.h>
#endif
#include <pinmux.h>
#include "can_internal.h"
#include "board_config.h"

#define CAN_STACK		2048u
#define CAN_NOTIF_BIT		0u
#define CAN_START_TIMEOUT_MS	100u
#define CAN_TX_TIMEOUT_MS	20u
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

static int transmit(const struct can_inst *inst)
{
	uint32_t bits;
	bool sent;
	int rc;

	/* With RX masked and TXRQ clear, any latched notification is old. */
	rc = service_irq(&inst->hw, NULL);
	if (rc != ULMK_OK) {
		return rc;
	}
	(void)ulmk_notif_poll(inst->irq_notif, 1u << CAN_NOTIF_BIT);
	request_tx(&inst->hw);
	rc = ulmk_notif_wait_timeout(inst->irq_notif, 1u << CAN_NOTIF_BIT,
				     &bits, CAN_TX_TIMEOUT_MS);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = service_irq(&inst->hw, &sent);
	if (rc != ULMK_OK) {
		return rc;
	}
	return sent ? ULMK_OK : ULMK_ECANCELED;
}

static int send_frame(const struct can_inst *inst, const can_frame_t *f)
{
	int rc;

	rc = prepare_tx(&inst->hw, f);
	if (rc != ULMK_OK) {
		return rc;
	}
	rx_interrupt(&inst->hw, false);
	rc = transmit(inst);
	rx_interrupt(&inst->hw, true);
	return rc;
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
#ifdef ULMK_USERSPACE_DRIVERS
	uint32_t id;
	uint32_t mask;
#endif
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
#ifdef ULMK_USERSPACE_DRIVERS
		rc = ulmk_can_decode_filter(msg, &id, &mask);
		if (rc == ULMK_OK) {
			hw_set_filter(&inst->hw, id, mask);
		}
		return rc;
#else
		return ULMK_EINVAL;
#endif
	}
}

static int start_controller(struct can_inst *inst)
{
	int rc;

	rc = map_controller(&inst->hw);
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
	attr.resource_mask = ULMK_BOARD_RESOURCE(CAN);
	tid = ulmk_thread_create(&attr);
	if (tid != ULMK_TID_INVALID && tid != (ulmk_tid_t)ULMK_EPERM) {
		/* The first rendezvous is private to root until hardware is ready. */
		if (ulmk_ep_call_timeout(ep, &ready, CAN_START_TIMEOUT_MS) == ULMK_OK &&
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

#ifdef ULMK_USERSPACE_DRIVERS
int ulmk_start_can(const struct ulmk_device_desc *desc,
		   const ulmk_boot_info_t *info, struct ulmk_device_binding *out)
{
	uint32_t bitrate;
	ulmk_tid_t tid;

	if (!desc || !info || !out || desc->instance >= CAN_MAX) {
		return ULMK_EINVAL;
	}
	bitrate = desc->config & ~ULMK_CAN_LOOPBACK;
	if (bitrate != 125000u && bitrate != 250000u && bitrate != 500000u) {
		return ULMK_ENOTSUP;
	}
	tid = can_init(desc->instance, bitrate, !!(desc->config & ULMK_CAN_LOOPBACK));
	if (tid == ULMK_TID_INVALID) {
		return ULMK_ESRCH;
	}
	out->server = tid;
	out->ep = g_can_eps[desc->instance];
	return ULMK_OK;
}
#endif
