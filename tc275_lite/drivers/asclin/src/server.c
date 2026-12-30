/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#ifdef ULMK_USERSPACE_DRIVERS
#include <ulmk/driver.h>
#endif
#include <pinmux.h>
#include "asclin_internal.h"
#include "_hardware.h"

#define ASCLIN_STACK_SIZE	2048u

ulmk_ep_t g_asclin_eps[ASCLIN_MAX] __attribute__((section(".user_bss")));
static struct uart_args instances[ASCLIN_MAX] __attribute__((section(".user_bss")));

/* bind_hw has boot lifetime. Retain each successful binding and its
 * notification across retries; detach is only for attached callbacks. */
static int start_irqs(struct uart_args *a)
{
	int rc;

	if (!a->tx_bound) {
		a->notif = ulmk_notif_create();
		if (a->notif == ULMK_NOTIF_INVALID) {
			return ULMK_ENOMEM;
		}
		rc = ulmk_irq_bind_hw(ASCLIN_TX_IRQ, a->notif, ASCLIN_NOTIF_TX,
				      ULMK_BOARD_SRC_ASCLIN0_TX);
		if (rc != ULMK_OK) {
			ulmk_notif_destroy(a->notif);
			return rc;
		}
		a->tx_bound = true;
	}
	if (!a->rx_bound) {
		rc = ulmk_irq_bind_hw(ASCLIN_RX_IRQ, a->notif, ASCLIN_NOTIF_RX,
				      ULMK_BOARD_SRC_ASCLIN0_RX);
		if (rc != ULMK_OK) {
			return rc;
		}
		a->rx_bound = true;
	}
	rc = ulmk_irq_enable(ASCLIN_TX_IRQ);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = ulmk_irq_enable(ASCLIN_RX_IRQ);
	if (rc != ULMK_OK) {
		ulmk_irq_disable(ASCLIN_TX_IRQ);
	}
	return rc;
}

static ulmk_tid_t spawn(struct uart_args *a)
{
	ulmk_thread_attr_t attr = {
		.name = "asclin", .priority = 1u,
		.stack_size = ASCLIN_STACK_SIZE, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
		.resource_mask = ULMK_BOARD_RESOURCE(ASCLIN0)
	};
	ulmk_tid_t tid;

	a->service.hw = a;
	a->service.caps = (ulmk_uart_caps_t){
		/* Smallest rate that rounds to a nonzero numerator at 16x. */
		.min_baud = 1u + (a->fa_hz - 1u) / (2u * ASCLIN_DENOM * 16u),
		.max_baud = a->fa_hz / 16u,
		.drain = false
	};
	/* The boot console starts before the tick is available. */
	tid = uart_spawn(&attr, &a->service, 0u);
	if (tid == ULMK_TID_INVALID) {
		ulmk_irq_disable(ASCLIN_RX_IRQ);
		ulmk_irq_disable(ASCLIN_TX_IRQ);
	}
	return tid;
}

ulmk_tid_t asclin_init(uint8_t n, const asclin_pins_t *pins,
		       uint32_t baud, uint32_t fa_hz)
{
	const asclin_pins_t def = {
		.tx_port = ULMK_BOARD_ASCLIN0_TX_PORT, .tx_pin = ULMK_BOARD_ASCLIN0_TX_PIN,
		.rx_port = ULMK_BOARD_ASCLIN0_RX_PORT, .rx_pin = ULMK_BOARD_ASCLIN0_RX_PIN,
		.rx_alti = ULMK_BOARD_ASCLIN0_RX_ALTI
	};
	struct uart_args *a;
	ulmk_tid_t tid;

	if (n != 0u || g_asclin_eps[n] != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	a = &instances[n];
	a->pins = pins ? *pins : def;
	a->fa_hz = fa_hz;
	a->numer = baud_numerator(baud, fa_hz);
	if (!a->numer || a->pins.rx_alti > 7u || a->pins.rx_pin >= 16u ||
	    a->pins.tx_pin >= 16u || (a->pins.tx_port == a->pins.rx_port &&
				      a->pins.tx_pin == a->pins.rx_pin)) {
		return ULMK_TID_INVALID;
	}
	/* Console-only boots do not go through board_services_init(). */
	if (!pinmux_started(0u) && pinmux_init(0u) == ULMK_TID_INVALID) {
		return ULMK_TID_INVALID;
	}
	a->service.ep = ulmk_ep_create();
	if (a->service.ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	tid = start_irqs(a) == ULMK_OK ? spawn(a) : ULMK_TID_INVALID;
	if (tid == ULMK_TID_INVALID) {
		ulmk_ep_destroy(a->service.ep);
		return ULMK_TID_INVALID;
	}
#ifdef ULMK_USERSPACE_DRIVERS
	a->server = tid;
#endif
	g_asclin_eps[n] = a->service.ep;
	return tid;
}

#ifdef ULMK_USERSPACE_DRIVERS
int ulmk_start_uart(const struct ulmk_device_desc *desc, const ulmk_boot_info_t *info,
		    struct ulmk_device_binding *out)
{
	uint8_t n = desc->instance;

	(void)info;
	if (n >= ASCLIN_MAX) {
		return ULMK_EINVAL;
	}
	if (g_asclin_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	/* The boot console owns the initial baud; discovery must not retune it. */
	if (desc->config && desc->config != ULMK_BOARD_CONSOLE_BAUD) {
		return ULMK_EINVAL;
	}
	out->ep = g_asclin_eps[n];
	out->server = instances[n].server;
	return ULMK_OK;
}
#endif
