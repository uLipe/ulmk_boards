/* SPDX-License-Identifier: MIT */
#include <can/_hardware.h>
#include <ulmk/driver.h>
#include "can_internal.h"
#include "../../common/_startup.h"

#define CAN_STACK_SIZE	2048u

ulmk_ep_t g_can_eps[CAN_MAX] __attribute__((section(".user_bss")));
static struct can_bus instances[CAN_MAX] __attribute__((section(".user_bss")));

ulmk_tid_t can_init(uint8_t n, uint32_t bitrate, uint32_t flags)
{
	ulmk_thread_attr_t attr = {
		.name = "can", .entry = can_server, .priority = 2u,
		.stack_size = CAN_STACK_SIZE, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
	};
	struct can_bus *bus;
	uint8_t nvic;
	ulmk_tid_t tid;

	if (n >= CAN_MAX || g_can_eps[n] != ULMK_EP_INVALID || bitrate != 500000u) {
		return ULMK_TID_INVALID;
	}
	bus = &instances[n];
	bus->ep = ulmk_ep_create();
	if (bus->ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	bus->index = n;
	bus->bitrate = bitrate;
	bus->loopback = (flags & CAN_FLAG_LOOPBACK) != 0u;
	bus->irq = n ? ULMK_BOARD_IRQ_FDCAN2 : ULMK_BOARD_IRQ_FDCAN1;
	nvic = n ? ULMK_BOARD_NVIC_FDCAN2_IT0 : ULMK_BOARD_NVIC_FDCAN1_IT0;
	attr.arg = bus;
	attr.resource_mask = ULMK_BOARD_RESOURCE(CAN_RAM) |
		(n ? ULMK_BOARD_RESOURCE(FDCAN2) : ULMK_BOARD_RESOURCE(FDCAN1));
	tid = start_irq_driver(&attr, bus->ep, bus->irq, nvic, &bus->irq_notif);
	if (tid == ULMK_TID_INVALID) {
		ulmk_ep_destroy(bus->ep);
		return tid;
	}
	g_can_eps[n] = bus->ep;
	return tid;
}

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
