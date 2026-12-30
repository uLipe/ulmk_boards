/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#ifdef ULMK_USERSPACE_DRIVERS
#include <ulmk/driver.h>
#endif
#include "_hardware.h"
#include "uart_internal.h"

#define UART_STACK_SIZE		2048u
#define UART_START_TIMEOUT_MS	100u

ulmk_ep_t g_uart_eps[UART_MAX] __attribute__((section(".user_bss")));
static struct uart_args g_args[UART_MAX] __attribute__((section(".user_bss")));

static int start_irq(struct uart_args *a)
{
	int rc;

	/* A bound notification survives a failed spawn; reuse it on retry. */
	if (a->irq_notif == ULMK_NOTIF_INVALID) {
		a->irq_notif = ulmk_notif_create();
		if (a->irq_notif == ULMK_NOTIF_INVALID) {
			return ULMK_ENOMEM;
		}
		rc = ulmk_irq_bind_hw(a->srpn, a->irq_notif, 0u,
				      ULMK_BOARD_NVIC_SRC(ULMK_BOARD_NVIC_USART1));
		if (rc != ULMK_OK) {
			(void)ulmk_notif_destroy(a->irq_notif);
			a->irq_notif = ULMK_NOTIF_INVALID;
			return rc;
		}
	}
	return ulmk_irq_enable(a->srpn);
}

ulmk_tid_t uart_init(uint8_t n, const uart_pins_t *pins,
		     uint32_t baud, uint32_t pclk_hz)
{
	ulmk_thread_attr_t attr = {
		.name = "uart", .priority = 1u,
		.stack_size = UART_STACK_SIZE, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
		.resource_mask = ULMK_BOARD_RESOURCE(USART1)
	};
	struct uart_args *a;
	ulmk_tid_t tid;
	const uart_pins_t def = {
		.tx_port = ULMK_BOARD_USART1_TX_PORT, .tx_pin = ULMK_BOARD_USART1_TX_PIN,
		.rx_port = ULMK_BOARD_USART1_RX_PORT, .rx_pin = ULMK_BOARD_USART1_RX_PIN,
		.af = ULMK_BOARD_USART1_AF
	};

	if (n >= UART_MAX || !baud || baud < uart_min_baud(pclk_hz) || baud > pclk_hz / 16u ||
	    g_uart_eps[n] != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}

	a = &g_args[n];
	a->pins = pins ? *pins : def;
	a->baud = baud;
	a->pclk_hz = pclk_hz;
	a->srpn = ULMK_BOARD_IRQ_USART1;
	a->service.hw = a;
	a->service.caps = (ulmk_uart_caps_t){
		.min_baud = uart_min_baud(pclk_hz),
		.max_baud = pclk_hz / 16u,
		.drain = true
	};
	a->service.ep = ulmk_ep_create();
	if (a->service.ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	if (start_irq(a) != ULMK_OK) {
		(void)ulmk_ep_destroy(a->service.ep);
		return ULMK_TID_INVALID;
	}
	tid = uart_spawn(&attr, &a->service, UART_START_TIMEOUT_MS);
	if (tid == ULMK_TID_INVALID) {
		(void)ulmk_irq_disable(a->srpn);
		(void)ulmk_ep_destroy(a->service.ep);
		return ULMK_TID_INVALID;
	}
	g_uart_eps[n] = a->service.ep;
	return tid;
}

#ifdef ULMK_USERSPACE_DRIVERS
int ulmk_start_uart(const struct ulmk_device_desc *desc, const ulmk_boot_info_t *info,
		    struct ulmk_device_binding *out)
{
	uint32_t baud = desc->config ? desc->config : ULMK_BOARD_CONSOLE_BAUD;
	ulmk_tid_t tid;

	(void)info;
	if (desc->instance >= UART_MAX || baud < uart_min_baud(ULMK_BOARD_FUART_HZ) ||
	    baud > ULMK_BOARD_FUART_HZ / 16u) {
		return ULMK_EINVAL;
	}
	tid = uart_init(desc->instance, NULL, baud, ULMK_BOARD_FUART_HZ);
	if (tid == ULMK_TID_INVALID) {
		return ULMK_ESRCH;
	}
	out->ep = g_uart_eps[desc->instance];
	out->server = tid;
	return ULMK_OK;
}
#endif
