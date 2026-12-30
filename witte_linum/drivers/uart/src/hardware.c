/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <pinmux.h>
#include "board_ll.h"
#include "_hardware.h"

static int pinmux_uart(const struct uart_args *a)
{
	pinmux_cfg_t cfg;
	int rc;

	cfg.port  = a->pins.tx_port;
	cfg.pin   = a->pins.tx_pin;
	cfg.dir   = PINMUX_DIR_OUT;
	cfg.pull  = PINMUX_PULL_NONE;
	cfg.alt   = a->pins.af;
	cfg.flags = 0u;
	rc = pinmux_config(0u, &cfg);
	if (rc != ULMK_OK) {
		return rc;
	}

	cfg.port  = a->pins.rx_port;
	cfg.pin   = a->pins.rx_pin;
	cfg.dir   = PINMUX_DIR_IN;
	cfg.pull  = PINMUX_PULL_UP;
	cfg.alt   = a->pins.af;
	cfg.flags = 0u;
	return pinmux_config(0u, &cfg);
}

static void hw_init(USART_TypeDef *us, uint32_t baud, uint32_t pclk)
{
	LL_USART_Disable(us);
	/* This server is the only CR1 writer. Cube's atomic LL direction
	 * and FIFO helpers use LDREX/STREX on a Device mapping.
	 */
	MODIFY_REG(us->CR1, USART_CR1_RE | USART_CR1_TE, LL_USART_DIRECTION_TX_RX);
	LL_USART_ConfigCharacter(us, LL_USART_DATAWIDTH_8B,
				 LL_USART_PARITY_NONE, LL_USART_STOPBITS_1);
	LL_USART_SetBaudRate(us, pclk, LL_USART_PRESCALER_DIV1,
			     LL_USART_OVERSAMPLING_16, baud);
	CLEAR_BIT(us->CR1, USART_CR1_TXEIE_TXFNFIE | USART_CR1_RXNEIE_RXFNEIE);
	LL_USART_Enable(us);
}

static int wait_event(struct uart_args *a, uint32_t event)
{
	USART_TypeDef *us = a->regs;
	uint32_t bits;
	int rc;
	int ack;

	/* Both directions share the IRQ. Only arm the requested event. */
	SET_BIT(us->CR1, event);
	rc = ulmk_notif_wait(a->irq_notif, 1u, &bits);
	CLEAR_BIT(us->CR1, event);
	ack = ulmk_irq_ack(a->srpn);
	return rc == ULMK_OK ? ack : rc;
}

int uart_hw_tx(struct uart_args *a, uint8_t byte)
{
	USART_TypeDef *us = a->regs;
	int ret;

	if (!LL_USART_IsActiveFlag_TXE(us)) {
		ret = wait_event(a, USART_CR1_TXEIE_TXFNFIE);
		if (ret != ULMK_OK) {
			return ret;
		}
		if (!LL_USART_IsActiveFlag_TXE(us)) {
			return ULMK_ETIMEOUT;
		}
	}
	LL_USART_TransmitData8(us, byte);
	return ULMK_OK;
}

int uart_hw_rx(struct uart_args *a, uint8_t *out, int blocking)
{
	USART_TypeDef *us = a->regs;
	int ret;

	if (LL_USART_IsActiveFlag_RXNE(us)) {
		*out = LL_USART_ReceiveData8(us);
		return ULMK_OK;
	}
	if (!blocking) {
		return ULMK_ETIMEOUT;
	}

	ret = wait_event(a, USART_CR1_RXNEIE_RXFNEIE);
	if (ret != ULMK_OK) {
		return ret;
	}
	if (!LL_USART_IsActiveFlag_RXNE(us)) {
		return ULMK_ETIMEOUT;
	}
	*out = LL_USART_ReceiveData8(us);
	return ULMK_OK;
}

int uart_hw_start(struct uart_args *a)
{
	int rc;

	a->regs = ulmk_mem_map_resource(ULMK_RESOURCE_ID_USART1,
					ULMK_PERM_READ | ULMK_PERM_WRITE);
	if (!a->regs) {
		return ULMK_ENOMEM;
	}
	rc = pinmux_uart(a);
	if (rc == ULMK_OK) {
		hw_init(a->regs, a->baud, a->pclk_hz);
	}
	return rc;
}

int uart_hw_baud(struct uart_args *a, uint32_t baud)
{
	if (!baud || baud < uart_min_baud(a->pclk_hz) || baud > a->pclk_hz / 16u) {
		return ULMK_EINVAL;
	}
	LL_USART_Disable((USART_TypeDef *)a->regs);
	LL_USART_SetBaudRate((USART_TypeDef *)a->regs, a->pclk_hz, LL_USART_PRESCALER_DIV1,
			     LL_USART_OVERSAMPLING_16, baud);
	LL_USART_Enable((USART_TypeDef *)a->regs);
	a->baud = baud;
	return ULMK_OK;
}

#ifdef ULMK_USERSPACE_DRIVERS
int uart_hw_drain(struct uart_args *a)
{
	USART_TypeDef *us = a->regs;
	int rc;

	if (LL_USART_IsActiveFlag_TC(us)) {
		return ULMK_OK;
	}
	rc = wait_event(a, USART_CR1_TCIE);
	if (rc != ULMK_OK) {
		return rc;
	}
	return LL_USART_IsActiveFlag_TC(us) ? ULMK_OK : ULMK_ETIMEOUT;
}
#endif
