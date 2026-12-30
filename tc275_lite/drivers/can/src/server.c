/* SPDX-License-Identifier: MIT */
#include <can/_hardware.h>
#include <pinmux.h>
#include <ulmk/driver.h>
#include "can_internal.h"

#define CAN_STACK		2048u
#define CAN_NOTIF_BIT		0u
#define CAN_START_TIMEOUT_MS	100u
#define CAN_SRPN		ULMK_BOARD_IRQ_CAN0
#define CAN_SRC			ULMK_BOARD_SRC_CAN0_INT0

ulmk_ep_t g_can_eps[CAN_MAX] __attribute__((section(".user_bss")));
static struct can_bus instances[CAN_MAX] __attribute__((section(".user_bss")));

/* Bind-only IRQs cannot be detached; retain a successful bind on retry. */
static int bind_irq(struct can_bus *bus)
{
	ulmk_notif_t notif;
	int rc;

	if (bus->irq_notif != ULMK_NOTIF_INVALID) {
		return ULMK_OK;
	}
	notif = ulmk_notif_create();
	if (notif == ULMK_NOTIF_INVALID) {
		return ULMK_ENOMEM;
	}
	rc = ulmk_irq_bind_hw(CAN_SRPN, notif, CAN_NOTIF_BIT, CAN_SRC);
	if (rc != ULMK_OK) {
		(void)ulmk_notif_destroy(notif);
		return rc;
	}
	bus->irq_notif = notif;
	return ULMK_OK;
}

ulmk_tid_t can_init(uint8_t n, uint32_t bitrate, int loopback)
{
	ulmk_thread_attr_t attr = {
		.name = "can", .entry = can_server, .priority = 3u,
		.stack_size = CAN_STACK, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
		.resource_mask = ULMK_BOARD_RESOURCE(CAN),
	};
	ulmk_msg_t ready = {0};
	struct can_bus *bus;
	ulmk_ep_t ep;
	ulmk_tid_t tid;
	int ret;

	if (n >= CAN_MAX || g_can_eps[n] != ULMK_EP_INVALID || !pinmux_started(0u)) {
		return ULMK_TID_INVALID;
	}

	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	bus = &instances[n];
	if (bind_irq(bus) != ULMK_OK) {
		(void)ulmk_ep_destroy(ep);
		return ULMK_TID_INVALID;
	}

	bus->index = n;
	bus->loopback = loopback != 0;
	bus->bitrate = bitrate ? bitrate : 500000u;
	bus->ep = ep;
	bus->irq = CAN_SRPN;

	attr.arg = bus;
	tid = ulmk_thread_create(&attr);
	if (tid != ULMK_TID_INVALID && tid != (ulmk_tid_t)ULMK_EPERM) {
		/* The first rendezvous is private to root until hardware is ready. */
		ret = ulmk_ep_call_timeout(ep, &ready, CAN_START_TIMEOUT_MS);
		if (ret == ULMK_OK && can_status(&ready, NULL) == ULMK_OK) {
			g_can_eps[n] = ep;
			return tid;
		}
		(void)ulmk_irq_disable(CAN_SRPN);
		if (ret != ULMK_OK) {
			(void)ulmk_thread_kill(tid);
		}
	}
	(void)ulmk_ep_destroy(ep);
	return ULMK_TID_INVALID;
}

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
