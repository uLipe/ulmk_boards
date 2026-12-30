/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "_hardware.h"
#include "uart_internal.h"
#include "../../common/_scalar.h"
#include "../../common/_startup.h"

#define UART_STACK_SIZE 2048u

ulmk_ep_t g_uart_eps[UART_MAX];
static struct uart_args g_args[UART_MAX] __attribute__((section(".user_bss")));

static void uart_server(void *arg)
{
	struct uart_args *a = (struct uart_args *)arg;
	ulmk_msg_t msg;
	ulmk_msg_t reply;
	ulmk_tid_t sender;
	uint32_t value;
	uint8_t b;
	int rc;

	if (!report_startup(a->ep, uart_hw_start(a))) {
		ulmk_thread_exit();
	}
	for (;;) {
		if (ulmk_ep_recv(a->ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		value = scalar_argument(&msg);
		b = 0u;
		switch (msg.label) {
		case UART_MSG_TX_BYTE:
			rc = value > UINT8_MAX ? ULMK_EINVAL : uart_hw_tx(a, value);
			break;
		case UART_MSG_RX_BYTE:
		case UART_MSG_RX_BYTE_NB:
			rc = uart_hw_rx(a, &b, msg.label == UART_MSG_RX_BYTE);
			break;
		case UART_MSG_SET_BAUD:
			rc = uart_hw_baud(a, value);
			break;
		default:
			rc = ULMK_EINVAL;
			break;
		}
		reply = scalar_reply(rc, b);
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

ulmk_tid_t uart_init(uint8_t n, const uart_pins_t *pins,
		     uint32_t baud, uint32_t pclk_hz)
{
	ulmk_thread_attr_t attr = {0};
	ulmk_ep_t ep;
	ulmk_tid_t tid;
	uart_pins_t def;

	if (n >= UART_MAX || !baud || baud > pclk_hz / 16u ||
	    g_uart_eps[n] != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}

	if (!pins) {
		def.tx_port = ULMK_BOARD_USART1_TX_PORT;
		def.tx_pin  = ULMK_BOARD_USART1_TX_PIN;
		def.rx_port = ULMK_BOARD_USART1_RX_PORT;
		def.rx_pin  = ULMK_BOARD_USART1_RX_PIN;
		def.af      = ULMK_BOARD_USART1_AF;
		pins = &def;
	}

	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}

	g_args[n].pins = *pins;
	g_args[n].baud = baud;
	g_args[n].pclk_hz = pclk_hz;
	g_args[n].ep = ep;
	g_args[n].srpn = ULMK_BOARD_IRQ_USART1;

	attr.name       = "uart";
	attr.entry      = uart_server;
	attr.arg        = &g_args[n];
	attr.priority   = 1u;
	attr.stack_size = UART_STACK_SIZE;
	attr.privilege  = ULMK_PRIV_DRIVER;
	attr.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ;
	attr.resource_mask = ULMK_BOARD_RESOURCE(USART1);

	tid = start_irq_driver(&attr, ep, g_args[n].srpn, ULMK_BOARD_NVIC_USART1,
			       &g_args[n].irq_notif);
	if (tid == ULMK_TID_INVALID) {
		ulmk_ep_destroy(ep);
		return ULMK_TID_INVALID;
	}
	g_uart_eps[n] = ep;
	return tid;
}
