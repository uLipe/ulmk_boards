/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#ifdef ULMK_USERSPACE_DRIVERS
#include <ulmk/driver.h>
#include "../../../../common/_caps.h"
#define ASCLIN_MSG_DRAIN	5u
#define ASCLIN_MSG_CAPS		6u
#endif
#include <pinmux.h>
#include "asclin_internal.h"
#include "_tc27d.h"

#define ASCLIN_STACK_SIZE	2048u
#define ASCLIN_NOTIF_TX		0u
#define ASCLIN_NOTIF_RX		1u
#define ASCLIN_TX_IRQ		ULMK_BOARD_IRQ_ASCLIN0_TX
#define ASCLIN_RX_IRQ		ULMK_BOARD_IRQ_ASCLIN0_RX

struct asclin_instance {
	asclin_pins_t pins;
	uint32_t fa_hz;
	uint16_t numer;
	ulmk_ep_t ep;
	ulmk_notif_t notif;
#ifdef ULMK_USERSPACE_DRIVERS
	ulmk_tid_t server;
#endif
	bool tx_bound;
	bool rx_bound;
};

ulmk_ep_t g_asclin_eps[ASCLIN_MAX] __attribute__((section(".user_bss")));
static struct asclin_instance instances[ASCLIN_MAX] __attribute__((section(".user_bss")));

static int prepare(struct uart *uart, const struct asclin_instance *a)
{
	pinmux_cfg_t cfg = {
		.port = a->pins.tx_port, .pin = a->pins.tx_pin,
		.dir = PINMUX_DIR_OUT, .alt = ULMK_BOARD_ASCLIN0_TX_ALT
	};
	int rc;

	rc = uart_map(uart);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = pinmux_config(0u, &cfg);
	if (rc != ULMK_OK) {
		return rc;
	}
	cfg = (pinmux_cfg_t){
		.port = a->pins.rx_port, .pin = a->pins.rx_pin,
		.dir = PINMUX_DIR_IN, .pull = PINMUX_PULL_UP
	};
	rc = pinmux_config(0u, &cfg);
	return rc == ULMK_OK ? uart_configure(uart, a->pins.rx_alti, a->numer) : rc;
}

static int wait_fifo(struct uart *uart, ulmk_notif_t notif, bool tx)
{
	uint8_t irq = tx ? ASCLIN_TX_IRQ : ASCLIN_RX_IRQ;
	uint32_t mask = 1u << (tx ? ASCLIN_NOTIF_TX : ASCLIN_NOTIF_RX);
	uint32_t bits;
	int ack;
	int rc;

	fifo_clear(uart, tx);
	/* The fast path may already have consumed a notified transition. */
	(void)ulmk_notif_poll(notif, mask);
	rc = ulmk_irq_ack(irq);
	if (rc != ULMK_OK) {
		return rc;
	}
	fifo_irq(uart, tx, true);
	/* A transition before enable needs no IRQ. A stale notification
	 * alone never authorizes an empty read or a full FIFO write. */
	if (!fifo_ready(uart, tx)) {
		rc = ulmk_notif_wait(notif, mask, &bits);
	}
	fifo_irq(uart, tx, false);
	fifo_clear(uart, tx);
	ack = ulmk_irq_ack(irq);
	if (rc != ULMK_OK || ack != ULMK_OK) {
		return rc == ULMK_OK ? ack : rc;
	}
	return fifo_ready(uart, tx) ? ULMK_OK : ULMK_ETIMEOUT;
}

static int handle(struct uart *uart, const struct asclin_instance *a,
		  const ulmk_msg_t *msg, uint8_t *byte)
{
	uint32_t arg = asclin_arg(msg);
	bool tx = msg->label == ASCLIN_MSG_TX_BYTE;
	uint16_t numer;
	uint8_t data;
	int rc;

#ifdef ULMK_USERSPACE_DRIVERS
	if (msg->label == ASCLIN_MSG_DRAIN) {
		/* Only FIFO IRQs are routed; TFL cannot prove the last stop bit. */
		return ULMK_ENOTSUP;
	}
#endif
	if (msg->label == ASCLIN_MSG_SET_BAUD) {
		numer = baud_numerator(arg, a->fa_hz);
		if (!numer) {
			return ULMK_EINVAL;
		}
		set_divider(uart, numer);
		return ULMK_OK;
	}
	if (tx ? arg > UINT8_MAX : (msg->label != ASCLIN_MSG_RX_BYTE &&
				    msg->label != ASCLIN_MSG_RX_BYTE_NB)) {
		return ULMK_EINVAL;
	}
	if (!fifo_ready(uart, tx)) {
		if (msg->label == ASCLIN_MSG_RX_BYTE_NB) {
			return ULMK_ETIMEOUT;
		}
		rc = wait_fifo(uart, a->notif, tx);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	data = (uint8_t)arg;
	transfer_byte(uart, tx, &data);
	if (!tx) {
		*byte = data;
	}
	return ULMK_OK;
}

static ulmk_msg_t dispatch(struct uart *uart, const struct asclin_instance *a,
			   const ulmk_msg_t *msg, int status)
{
	uint8_t byte = 0u;

	if (status != ULMK_OK || msg->label == ASCLIN_MSG_READY) {
		return asclin_reply(status, 0u);
	}
#ifdef ULMK_USERSPACE_DRIVERS
	if (msg->label == ASCLIN_MSG_CAPS) {
		uint32_t scale = ASCLIN_DENOM * 16u;

		return uart_caps_reply((a->fa_hz / 2u + scale - 1u) / scale,
				       a->fa_hz / 16u, false);
	}
#endif
	status = handle(uart, a, msg, &byte);
	return asclin_reply(status, byte);
}

static void asclin_server(void *arg)
{
	const struct asclin_instance *a = arg;
	struct uart uart;
	ulmk_msg_t msg;
	ulmk_msg_t reply;
	ulmk_tid_t sender;
	int status;

	status = prepare(&uart, a);
	for (;;) {
		if (ulmk_ep_recv(a->ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		reply = dispatch(&uart, a, &msg, status);
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

/* bind_hw has boot lifetime. Retain each successful binding and its
 * notification across retries; detach is only for attached callbacks. */
static int start_irqs(struct asclin_instance *a)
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

static ulmk_tid_t spawn(struct asclin_instance *a)
{
	ulmk_thread_attr_t attr = {
		.name = "asclin", .entry = asclin_server, .arg = a, .priority = 1u,
		.stack_size = ASCLIN_STACK_SIZE, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
		.resource_mask = ULMK_BOARD_RESOURCE(ASCLIN0)
	};
	ulmk_msg_t ready = asclin_request(ASCLIN_MSG_READY, 0);
	ulmk_tid_t tid;

	tid = ulmk_thread_create(&attr);
	if (tid != ULMK_TID_INVALID && (int32_t)tid != ULMK_EPERM) {
		/* Root blocks here before the tick starts. Only the server
		 * can confirm its MMIO mapping, pinmux and clock handshake. */
		if (ulmk_ep_call(a->ep, &ready) == ULMK_OK &&
		    asclin_result(&ready, NULL) == ULMK_OK) {
			return tid;
		}
		ulmk_thread_kill(tid);
	}
	ulmk_irq_disable(ASCLIN_RX_IRQ);
	ulmk_irq_disable(ASCLIN_TX_IRQ);
	return ULMK_TID_INVALID;
}

ulmk_tid_t asclin_init(uint8_t n, const asclin_pins_t *pins,
		       uint32_t baud, uint32_t fa_hz)
{
	const asclin_pins_t def = {
		.tx_port = ULMK_BOARD_ASCLIN0_TX_PORT, .tx_pin = ULMK_BOARD_ASCLIN0_TX_PIN,
		.rx_port = ULMK_BOARD_ASCLIN0_RX_PORT, .rx_pin = ULMK_BOARD_ASCLIN0_RX_PIN,
		.rx_alti = ULMK_BOARD_ASCLIN0_RX_ALTI
	};
	struct asclin_instance *a;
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
	a->ep = ulmk_ep_create();
	if (a->ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	tid = start_irqs(a) == ULMK_OK ? spawn(a) : ULMK_TID_INVALID;
	if (tid == ULMK_TID_INVALID) {
		ulmk_ep_destroy(a->ep);
		return ULMK_TID_INVALID;
	}
#ifdef ULMK_USERSPACE_DRIVERS
	a->server = tid;
#endif
	g_asclin_eps[n] = a->ep;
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
