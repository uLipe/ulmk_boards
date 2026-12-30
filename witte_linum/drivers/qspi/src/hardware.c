/* SPDX-License-Identifier: MIT */
/*
 * No QUADSPI LL in CubeH7. Even HAL_QSPI_Command_IT polls BUSY with
 * HAL_GetTick. Use CMSIS fields and the server's IRQ notification instead.
 */
#include <ulmk/microkernel.h>
#include <pinmux.h>
#include "board_config.h"
#include "board_ll.h"
#include "_hardware.h"

#define QSPI_CLEAR	(QUADSPI_FCR_CTCF | QUADSPI_FCR_CTEF | \
			 QUADSPI_FCR_CSMF | QUADSPI_FCR_CTOF)
#define QSPI_ABORT_MS	10u
#define QSPI_ADDR_BITS	24u

static QUADSPI_TypeDef *qspi __attribute__((section(".user_bss")));
static ulmk_notif_t event __attribute__((section(".user_bss")));

static int configure_pads(void)
{
	/* IO3/IO2 idle high (HOLD#/WP#) in single-line mode. */
	static const struct {
		uint8_t port;
		uint8_t pin;
		uint8_t af;
	} pads[] = {
		{ 6u, 6u, 10u }, { 5u, 6u, 9u }, { 5u, 7u, 9u },
		{ 5u, 8u, 10u }, { 5u, 9u, 10u }, { 5u, 10u, 9u },
	};
	pinmux_cfg_t cfg = {
		.dir = PINMUX_DIR_OUT, .pull = PINMUX_PULL_UP,
		.flags = PINMUX_F_VERY_HIGH_SPEED,
	};
	size_t i;
	int ret;

	for (i = 0u; i < sizeof(pads) / sizeof(pads[0]); i++) {
		cfg.port = pads[i].port;
		cfg.pin = pads[i].pin;
		cfg.alt = pads[i].af;
		ret = pinmux_config(0u, &cfg);
		if (ret != ULMK_OK) {
			return ret;
		}
	}
	return ULMK_OK;
}

static int clear_events(void)
{
	WRITE_REG(qspi->FCR, QSPI_CLEAR);
	__DSB();
	return ulmk_irq_ack(ULMK_BOARD_IRQ_QSPI);
}

int qspi_hw_prepare(void)
{
	ulmk_notif_t notif;
	int ret;

	if (!qspi) {
		qspi = ulmk_mem_map_resource(ULMK_RESOURCE_ID_QSPI,
					     ULMK_PERM_READ | ULMK_PERM_WRITE);
		if (!qspi) {
			return ULMK_ENOMEM;
		}
	}
	ret = configure_pads();
	if (ret != ULMK_OK) {
		return ret;
	}
	if (!event) {
		notif = ulmk_notif_create();
		if (!notif) {
			return ULMK_ENOSPC;
		}
		ret = ulmk_irq_bind_hw(ULMK_BOARD_IRQ_QSPI, notif, 0u,
				       ULMK_BOARD_NVIC_SRC(ULMK_BOARD_NVIC_QSPI));
		if (ret != ULMK_OK) {
			if (ulmk_notif_destroy(notif) != ULMK_OK) {
				return ULMK_ECANCELED;
			}
			return ret;
		}
		event = notif;
	}
	WRITE_REG(qspi->CR, 0u);
	WRITE_REG(qspi->DCR, ((QSPI_ADDR_BITS - 1u) << QUADSPI_DCR_FSIZE_Pos) |
		  (7u << QUADSPI_DCR_CSHT_Pos));
	WRITE_REG(qspi->FCR, QSPI_CLEAR);
	WRITE_REG(qspi->CR, (ULMK_BOARD_QSPI_PRESCALER << QUADSPI_CR_PRESCALER_Pos) |
		  QUADSPI_CR_SSHIFT | QUADSPI_CR_TCIE | QUADSPI_CR_TEIE | QUADSPI_CR_EN);
	__DSB();
	if (!(qspi->CR & QUADSPI_CR_EN)) {
		return ULMK_ECANCELED;
	}
	return ulmk_irq_enable(ULMK_BOARD_IRQ_QSPI);
}

static uint32_t fifo_count(uint32_t sr)
{
	return (sr & QUADSPI_SR_FLEVEL) >> QUADSPI_SR_FLEVEL_Pos;
}

static void read_fifo(uint8_t *data, size_t len)
{
	volatile uint8_t *dr = (volatile uint8_t *)&qspi->DR;
	size_t i;

	/* Exactly one byte per pop, including the last partial word. */
	for (i = 0u; i < len; i++) {
		uint8_t byte = READ_REG(*dr);

		if (data) {
			data[i] = byte;
		}
	}
}

static int recover(void)
{
	uint32_t bits;
	int ret;

	ret = clear_events();
	if (ret != ULMK_OK) {
		return ret;
	}
	/* Drop any pending notification from the failed transfer before abort. */
	(void)ulmk_notif_poll(event, 1u);
	if ((qspi->SR & QUADSPI_SR_BUSY) || (qspi->CR & QUADSPI_CR_ABORT)) {
		if (!(qspi->CR & QUADSPI_CR_ABORT)) {
			SET_BIT(qspi->CR, QUADSPI_CR_ABORT);
		}
		ret = ulmk_notif_wait_timeout(event, 1u, &bits, QSPI_ABORT_MS);
		if (ret != ULMK_OK) {
			return ret;
		}
		if (!(qspi->SR & QUADSPI_SR_TCF) ||
		    (qspi->SR & (QUADSPI_SR_BUSY | QUADSPI_SR_TEF)) ||
		    (qspi->CR & QUADSPI_CR_ABORT)) {
			ret = clear_events();
			return ret == ULMK_OK ? ULMK_ECANCELED : ret;
		}
	}
	read_fifo(NULL, fifo_count(qspi->SR));
	return clear_events();
}

static int transfer(uint32_t ccr, uint32_t address, uint8_t *data, size_t len,
		    uint32_t timeout_ms, struct qspi_status *status)
{
	uint32_t bits;
	int ret;
	int cleanup;

	if ((qspi->SR & (QUADSPI_SR_BUSY | QUADSPI_SR_FLEVEL)) ||
	    (qspi->CR & QUADSPI_CR_ABORT)) {
		ret = recover();
	} else {
		ret = clear_events();
	}
	if (ret != ULMK_OK) {
		return ret;
	}
	(void)ulmk_notif_poll(event, 1u);
	WRITE_REG(qspi->DLR, len ? len - 1u : 0u);
	WRITE_REG(qspi->CCR, ccr);
	if (ccr & QUADSPI_CCR_ADMODE) {
		WRITE_REG(qspi->AR, address);
	}
	ret = ulmk_notif_wait_timeout(event, 1u, &bits, timeout_ms);
	status->sr = qspi->SR;
	status->cr = qspi->CR;
	if (ret == ULMK_OK &&
	    ((status->sr & QUADSPI_SR_TEF) || !(status->sr & QUADSPI_SR_TCF) ||
	     fifo_count(status->sr) != len)) {
		ret = ULMK_ECANCELED;
	}
	if (ret != ULMK_OK) {
		cleanup = recover();
		return cleanup == ULMK_OK ? ret : cleanup;
	}
	read_fifo(data, len);
	return clear_events();
}

static int wake_flash(uint32_t timeout_ms, struct qspi_status *status)
{
	/* Exit QPI, enable reset, reset, release power-down. */
	static const uint32_t commands[] = {
		QUADSPI_CCR_IMODE | 0xffu, QUADSPI_CCR_IMODE_0 | 0x66u,
		QUADSPI_CCR_IMODE_0 | 0x99u, QUADSPI_CCR_IMODE_0 | 0xabu,
	};
	size_t i;
	int ret;

	for (i = 0u; i < sizeof(commands) / sizeof(commands[0]); i++) {
		ret = transfer(commands[i], 0u, NULL, 0u, timeout_ms, status);
		if (ret != ULMK_OK) {
			return ret;
		}
		if (i >= 2u) {
			/* tRST and tRES must include at least one whole tick. */
			ret = ulmk_sleep_ms(2u);
			if (ret != ULMK_OK) {
				return ret;
			}
		}
	}
	return ULMK_OK;
}

int qspi_hw_read(bool addressed, uint32_t value, uint8_t *data, size_t len,
		 uint32_t timeout_ms, struct qspi_status *status)
{
	uint32_t ccr = QUADSPI_CCR_FMODE_0 | QUADSPI_CCR_IMODE_0 | QUADSPI_CCR_DMODE_0;
	int ret;

	if (addressed) {
		ccr |= QUADSPI_CCR_ADMODE_0 | QUADSPI_CCR_ADSIZE_1 |
		       (8u << QUADSPI_CCR_DCYC_Pos) | 0x0bu;
	} else {
		if (value == 0x9fu) {
			ret = wake_flash(timeout_ms, status);
			if (ret != ULMK_OK) {
				return ret;
			}
		}
		ccr |= value;
	}
	return transfer(ccr, value, data, len, timeout_ms, status);
}
