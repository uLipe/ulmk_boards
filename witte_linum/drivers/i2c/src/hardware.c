/* SPDX-License-Identifier: MIT */
#include <dma.h>
#include <pinmux.h>
#include "board_ll.h"
#include "stm32h7xx_ll_i2c.h"
#include <i2c/_hardware.h>

#define DMA_TIMEOUT_MS		10u
#define STOP_TIMEOUT_MS		5u
#define I2C_ERRORS	(I2C_ISR_BERR | I2C_ISR_ARLO | I2C_ISR_OVR | I2C_ISR_TIMEOUT)
#define I2C_CLEAR	(I2C_ICR_STOPCF | I2C_ICR_NACKCF | I2C_ICR_BERRCF | \
			 I2C_ICR_ARLOCF | I2C_ICR_OVRCF | I2C_ICR_TIMOUTCF)

/*
 * PCLK1, analog filter on, DNF=0. AN4235: allow >= 2*(50 ns + 2 clocks)
 * for sync. SCLDEL/SDADEL cover rise/fall <= 300 ns (1 us rise at 100 kHz).
 * 400 kHz: 50 ns * (21 high + 27 low); 100 kHz: 100 ns * (47 + 52).
 */
_Static_assert(ULMK_BOARD_FAPB1_HZ == 120000000u, "recompute I2C3 timing");
#define TIMING_400K	0x5075141au
#define TIMING_100K	0xb0c32e33u

static int configure_pads(void)
{
	pinmux_cfg_t cfg = {
		.port = ULMK_BOARD_I2C_SCL_PORT, .pin = ULMK_BOARD_I2C_SCL_PIN,
		.alt = ULMK_BOARD_I2C_AF, .dir = PINMUX_DIR_OUT,
		.pull = PINMUX_PULL_UP, .flags = PINMUX_F_OPENDRAIN,
	};
	int rc;

	rc = pinmux_config(0u, &cfg);
	if (rc != ULMK_OK) {
		return rc;
	}
	cfg.port = ULMK_BOARD_I2C_SDA_PORT;
	cfg.pin = ULMK_BOARD_I2C_SDA_PIN;
	return pinmux_config(0u, &cfg);
}

int i2c_hw_init(struct i2c_bus *bus)
{
	I2C_TypeDef *i2c;
	int rc;

	i2c = ulmk_mem_map((void *)(uintptr_t)ULMK_BOARD_I2C3_BASE,
			   ULMK_BOARD_I2C_MAP_SIZE, ULMK_PERM_READ | ULMK_PERM_WRITE,
			   ULMK_MMAP_PERIPH);
	if (!i2c) {
		return ULMK_ENOMEM;
	}
	rc = configure_pads();
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = dma_channel_open(ULMK_BOARD_DMA_SLOT_I2C_TX, ULMK_BOARD_DMAMUX_I2C3_TX,
			      DMA_FLAG_DIR_M2P | DMA_FLAG_MINC);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = dma_channel_open(ULMK_BOARD_DMA_SLOT_I2C_RX, ULMK_BOARD_DMAMUX_I2C3_RX,
			      DMA_FLAG_MINC);
	if (rc != ULMK_OK) {
		(void)dma_channel_close(ULMK_BOARD_DMA_SLOT_I2C_TX);
		return rc;
	}
	bus->controller = i2c;
	LL_I2C_WriteReg(i2c, CR1, 0u);
	LL_I2C_SetTiming(i2c, bus->bitrate_hz == 100000u ? TIMING_100K : TIMING_400K);
	LL_I2C_WriteReg(i2c, ICR, I2C_CLEAR);
	LL_I2C_EnableDMAReq_TX(i2c);
	LL_I2C_EnableDMAReq_RX(i2c);
	/* AUTOEND also generates STOP on NACK. No separate ER vector is bound. */
	LL_I2C_EnableIT_STOP(i2c);
	LL_I2C_Enable(i2c);
	return ULMK_OK;
}

static int finish_phase(struct i2c_bus *bus, uint32_t expected, int rc)
{
	I2C_TypeDef *i2c = bus->controller;
	uint32_t status = LL_I2C_ReadReg(i2c, ISR);
	uint32_t bits;
	int ack;

	if (rc == ULMK_OK && !(status & (expected | I2C_ISR_STOPF | I2C_ERRORS))) {
		rc = ulmk_notif_wait_timeout(bus->notif, 1u, &bits, STOP_TIMEOUT_MS);
		status = LL_I2C_ReadReg(i2c, ISR);
	}
	/* TC stays asserted until START/STOP; mask it before rearming the IRQ. */
	LL_I2C_DisableIT_TC(i2c);
	/* A rejected address may prevent DMA completion altogether. */
	if (status & I2C_ERRORS) {
		rc = ULMK_EPERM;
	} else if (status & I2C_ISR_NACKF) {
		rc = ULMK_ESRCH;
	} else if (expected == I2C_ISR_TC && (status & I2C_ISR_STOPF)) {
		rc = ULMK_EPERM;
	} else if (!(status & expected) && rc == ULMK_OK) {
		rc = ULMK_ETIMEOUT;
	}
	if (rc != ULMK_OK) {
		/* Reset the local transfer/FIFO, never drive STOP after ARLO. */
		LL_I2C_Disable(i2c);
	}
	LL_I2C_WriteReg(i2c, ICR, I2C_CLEAR);
	ack = ulmk_irq_ack(bus->irq);
	(void)ulmk_notif_poll(bus->notif, 1u);
	if (rc != ULMK_OK) {
		LL_I2C_Enable(i2c);
		return rc;
	}
	return ack;
}

static int transfer(struct i2c_bus *bus, uint8_t addr7, uint8_t *data,
		    uint8_t len, bool read, uint32_t mode)
{
	I2C_TypeDef *i2c = bus->controller;
	uint8_t slot = read ? ULMK_BOARD_DMA_SLOT_I2C_RX : ULMK_BOARD_DMA_SLOT_I2C_TX;
	uint32_t dir = read ? LL_I2C_DMA_REG_DATA_RECEIVE : LL_I2C_DMA_REG_DATA_TRANSMIT;
	uintptr_t reg;
	int rc = ULMK_OK;

	LL_I2C_WriteReg(i2c, ICR, I2C_CLEAR);
	if (len) {
		/* DMA consumes a physical address, not the server's MMIO mapping. */
		reg = LL_I2C_DMA_GetRegAddr((I2C_TypeDef *)(uintptr_t)ULMK_BOARD_I2C3_BASE,
					    dir);
		rc = dma_arm(slot, reg, read ? NULL : data, len);
		if (rc != ULMK_OK) {
			return finish_phase(bus, I2C_ISR_STOPF, rc);
		}
	}
	if (mode == LL_I2C_MODE_SOFTEND) {
		LL_I2C_EnableIT_TC(i2c);
	}
	LL_I2C_HandleTransfer(i2c, addr7 << 1, LL_I2C_ADDRSLAVE_7BIT, len, mode,
			      read ? LL_I2C_GENERATE_START_READ : LL_I2C_GENERATE_START_WRITE);
	if (len) {
		rc = dma_wait(slot, read ? data : NULL, read ? len : 0u, DMA_TIMEOUT_MS);
	}
	return finish_phase(bus, mode == LL_I2C_MODE_SOFTEND ? I2C_ISR_TC : I2C_ISR_STOPF, rc);
}

int i2c_hw_phase(struct i2c_bus *bus, uint8_t addr7, uint8_t *data,
		 uint8_t len, bool read)
{
	if (LL_I2C_IsActiveFlag_BUSY((I2C_TypeDef *)bus->controller)) {
		return ULMK_EDEADLK;
	}
	return transfer(bus, addr7, data, len, read, LL_I2C_MODE_AUTOEND);
}

int i2c_hw_write_read(struct i2c_bus *bus, uint8_t addr7, uint8_t *data,
		      uint8_t wlen, uint8_t rlen)
{
	int rc;

	if (LL_I2C_IsActiveFlag_BUSY((I2C_TypeDef *)bus->controller)) {
		return ULMK_EDEADLK;
	}
	rc = transfer(bus, addr7, data, wlen, false, LL_I2C_MODE_SOFTEND);
	if (rc != ULMK_OK) {
		return rc;
	}
	return transfer(bus, addr7, data, rlen, true, LL_I2C_MODE_AUTOEND);
}
