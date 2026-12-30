/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#ifdef ULMK_USERSPACE_DRIVERS
#include <ulmk/can.h>
#include <ulmk/driver.h>
#endif
#include "can_internal.h"
#include "_hardware.h"
#include "../../common/_startup.h"

#define CAN_STACK_SIZE	2048u

struct can_instance {
	struct can_bus bus;
	ulmk_ep_t ep;
};

ulmk_ep_t g_can_eps[CAN_MAX];
static struct can_instance instances[CAN_MAX] __attribute__((section(".user_bss")));

static int dispatch(const struct can_bus *bus, const ulmk_msg_t *msg, ulmk_msg_t *reply)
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
		return rc == ULMK_OK ? can_hw_send(bus, &frame) : rc;
	case CAN_MSG_RECV:
		rc = can_hw_recv(bus, &frame);
		if (rc == ULMK_OK) {
			can_pack_recv(reply, &frame);
		}
		return rc;
	default:
#ifdef ULMK_USERSPACE_DRIVERS
		rc = ulmk_can_decode_filter(msg, &id, &mask);
		if (rc == ULMK_OK) {
			can_hw_set_filter(bus, id, mask);
		}
		return rc;
#else
		return ULMK_EINVAL;
#endif
	}
}

static void can_server(void *arg)
{
	struct can_instance *inst = arg;
	ulmk_msg_t msg;
	ulmk_msg_t reply;
	ulmk_tid_t sender;
	int rc;

	if (!report_startup(inst->ep, can_hw_start(&inst->bus))) {
		ulmk_thread_exit();
	}
	for (;;) {
		if (ulmk_ep_recv(inst->ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		reply = (ulmk_msg_t){0};
		rc = dispatch(&inst->bus, &msg, &reply);
		can_set_status(&reply, rc);
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

ulmk_tid_t can_init(uint8_t n, uint32_t bitrate, uint32_t flags)
{
	ulmk_thread_attr_t attr = {
		.name = "can", .entry = can_server, .priority = 2u,
		.stack_size = CAN_STACK_SIZE, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
	};
	struct can_instance *inst;
	uint8_t nvic;
	ulmk_tid_t tid;

	if (n >= CAN_MAX || g_can_eps[n] != ULMK_EP_INVALID || bitrate != 500000u) {
		return ULMK_TID_INVALID;
	}
	inst = &instances[n];
	inst->ep = ulmk_ep_create();
	if (inst->ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	inst->bus.index = n;
	inst->bus.loopback = (flags & CAN_FLAG_LOOPBACK) != 0u;
	inst->bus.irq = n ? ULMK_BOARD_IRQ_FDCAN2 : ULMK_BOARD_IRQ_FDCAN1;
	nvic = n ? ULMK_BOARD_NVIC_FDCAN2_IT0 : ULMK_BOARD_NVIC_FDCAN1_IT0;
	attr.arg = inst;
	attr.resource_mask = ULMK_BOARD_RESOURCE(CAN_RAM) |
		(n ? ULMK_BOARD_RESOURCE(FDCAN2) : ULMK_BOARD_RESOURCE(FDCAN1));
	tid = start_irq_driver(&attr, inst->ep, inst->bus.irq, nvic, &inst->bus.irq_notif);
	if (tid == ULMK_TID_INVALID) {
		ulmk_ep_destroy(inst->ep);
		return tid;
	}
	g_can_eps[n] = inst->ep;
	return tid;
}

#ifdef ULMK_USERSPACE_DRIVERS
int ulmk_start_can(const struct ulmk_device_desc *desc,
		   const ulmk_boot_info_t *info, struct ulmk_device_binding *out)
{
	uint32_t flags;
	ulmk_tid_t tid;

	if (!desc || !info || !out || desc->instance >= CAN_MAX) {
		return ULMK_EINVAL;
	}
	if ((desc->config & ~ULMK_CAN_LOOPBACK) != 500000u) {
		return ULMK_ENOTSUP;
	}
	flags = (desc->config & ULMK_CAN_LOOPBACK) ? CAN_FLAG_LOOPBACK : 0u;
	tid = can_init(desc->instance, 500000u, flags);
	if (tid == ULMK_TID_INVALID) {
		return ULMK_ESRCH;
	}
	out->server = tid;
	out->ep = g_can_eps[desc->instance];
	return ULMK_OK;
}
#endif
