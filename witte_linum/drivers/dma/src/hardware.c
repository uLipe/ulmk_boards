/* SPDX-License-Identifier: MIT */
#include <stddef.h>
#include <stdint.h>
#include <ulmk/microkernel.h>
#include <dma.h>
#include <dma/_hardware.h>
#include "board_ll.h"

#define DMA_CACHE_LINE	32u

_Static_assert(DMA_XFER_MAX <= DMA_CACHE_LINE, "DMA buffer too small");

struct dma_route {
	uintptr_t periph;
	uint32_t flags;
	uint8_t request;
	uint8_t irq;
	uint8_t nvic;
	uint8_t shift;
};

/* A client may name a peripheral register, never an arbitrary bus address. */
static const struct dma_route routes[DMA_MAX_SLOTS] = {
	[ULMK_BOARD_DMA_SLOT_ADC] = {
		ULMK_BOARD_ADC1_BASE + offsetof(ADC_TypeDef, DR),
		DMA_FLAG_PSIZE_16 | DMA_FLAG_MSIZE_16, LL_DMAMUX1_REQ_ADC1,
		ULMK_BOARD_IRQ_DMA_STR0, ULMK_BOARD_NVIC_DMA1_STR0,
		DMA_LISR_FEIF0_Pos,
	},
	[ULMK_BOARD_DMA_SLOT_I2C_TX] = {
		ULMK_BOARD_I2C3_BASE + offsetof(I2C_TypeDef, TXDR),
		DMA_FLAG_DIR_M2P | DMA_FLAG_MINC, LL_DMAMUX1_REQ_I2C3_TX,
		ULMK_BOARD_IRQ_DMA_STR1, ULMK_BOARD_NVIC_DMA1_STR1,
		DMA_LISR_FEIF1_Pos,
	},
	[ULMK_BOARD_DMA_SLOT_I2C_RX] = {
		ULMK_BOARD_I2C3_BASE + offsetof(I2C_TypeDef, RXDR),
		DMA_FLAG_MINC, LL_DMAMUX1_REQ_I2C3_RX,
		ULMK_BOARD_IRQ_DMA_STR2, ULMK_BOARD_NVIC_DMA1_STR2,
		DMA_LISR_FEIF2_Pos,
	},
};

static DMA_TypeDef *dma __attribute__((section(".user_bss")));
static DMAMUX_Channel_TypeDef *mux __attribute__((section(".user_bss")));
static ulmk_notif_t events[DMA_MAX_SLOTS] __attribute__((section(".user_bss")));
/* Invalidation must not discard another slot or the channel metadata. */
static _Alignas(DMA_CACHE_LINE) uint8_t buffers[DMA_MAX_SLOTS][DMA_CACHE_LINE]
	__attribute__((section(".user_bss")));

static int bind_stream(uint8_t slot)
{
	const struct dma_route *route = &routes[slot];
	ulmk_notif_t notif;
	int ret;

	/* A bound notification has no unbind syscall. Keep it across retries. */
	if (!events[slot]) {
		notif = ulmk_notif_create();
		if (!notif) {
			return ULMK_ENOSPC;
		}
		ret = ulmk_irq_bind_hw(route->irq, notif, 0u,
				       ULMK_BOARD_NVIC_SRC(route->nvic));
		if (ret != ULMK_OK) {
			if (ulmk_notif_destroy(notif) != ULMK_OK) {
				return ULMK_ECANCELED;
			}
			return ret;
		}
		events[slot] = notif;
	}
	return ulmk_irq_enable(route->irq);
}

int dma_hw_prepare(void)
{
	uint32_t rw = ULMK_PERM_READ | ULMK_PERM_WRITE;
	uint8_t i;
	int ret;

	if (!dma) {
		dma = ulmk_mem_map_resource(ULMK_RESOURCE_ID_DMA1, rw);
		if (!dma) {
			return ULMK_ENOMEM;
		}
	}
	if (!mux) {
		mux = ulmk_mem_map_resource(ULMK_RESOURCE_ID_DMAMUX1, rw);
		if (!mux) {
			return ULMK_ENOMEM;
		}
	}
	for (i = 0u; i < DMA_MAX_SLOTS; i++) {
		ret = bind_stream(i);
		if (ret != ULMK_OK) {
			return ret;
		}
	}
	return ULMK_OK;
}

int dma_hw_validate(uint8_t slot, uint32_t request, uint32_t flags)
{
	if (request != routes[slot].request || flags != routes[slot].flags) {
		return ULMK_EINVAL;
	}
	return ULMK_OK;
}

uint8_t *dma_hw_buffer(uint8_t slot)
{
	/* EN stays set during the final bus transaction of a cancelled stream. */
	return LL_DMA_IsEnabledStream(dma, slot) ? NULL : buffers[slot];
}

static int clear_stream(uint8_t slot)
{
	uint32_t flags = DMA_LIFCR_CFEIF0 | DMA_LIFCR_CDMEIF0 |
			 DMA_LIFCR_CTEIF0 | DMA_LIFCR_CHTIF0 | DMA_LIFCR_CTCIF0;

	/* One W1C for this stream only, before unmasking the NVIC line. */
	LL_DMA_WriteReg(dma, LIFCR, flags << routes[slot].shift);
	__DSB();
	return ulmk_irq_ack(routes[slot].irq);
}

int dma_hw_arm(uint8_t slot, uintptr_t periph, uint32_t len)
{
	const struct dma_route *route = &routes[slot];
	uint8_t *buf = dma_hw_buffer(slot);
	uint32_t config = LL_DMA_DIRECTION_PERIPH_TO_MEMORY;
	int ret;

	if (!buf) {
		return ULMK_ECANCELED;
	}
	if (periph != route->periph ||
	    ((route->flags & DMA_FLAG_MSIZE_16) && len != sizeof(uint16_t))) {
		return ULMK_EINVAL;
	}
	if (route->flags & DMA_FLAG_DIR_M2P) {
		config |= LL_DMA_DIRECTION_MEMORY_TO_PERIPH;
		ret = ulmk_dcache_clean(buf, DMA_CACHE_LINE);
	} else {
		ret = ulmk_dcache_invalidate(buf, DMA_CACHE_LINE);
	}
	if (ret != ULMK_OK) {
		return ret;
	}
	ret = clear_stream(slot);
	if (ret != ULMK_OK) {
		return ret;
	}
	/* Discard a late abort IRQ once, while EN is still clear. */
	(void)ulmk_notif_poll(events[slot], 1u);
	if (route->flags & DMA_FLAG_MINC) {
		config |= LL_DMA_MEMORY_INCREMENT;
	}
	if (route->flags & DMA_FLAG_PSIZE_16) {
		config |= LL_DMA_PDATAALIGN_HALFWORD | LL_DMA_MDATAALIGN_HALFWORD;
		len /= 2u;
	}
	LL_DMAMUX_SetRequestID(mux, slot, route->request);
	LL_DMA_ConfigTransfer(dma, slot, config);
	LL_DMA_SetPeriphAddress(dma, slot, periph);
	LL_DMA_SetMemoryAddress(dma, slot, (uint32_t)(uintptr_t)buf);
	LL_DMA_SetDataLength(dma, slot, len);
	LL_DMA_EnableIT_TE(dma, slot);
	LL_DMA_EnableIT_DME(dma, slot);
	LL_DMA_EnableIT_FE(dma, slot);
	LL_DMA_EnableIT_TC(dma, slot);
	LL_DMA_EnableStream(dma, slot);
	__DSB();
	/* An immediate completion can already have cleared EN. */
	if (!LL_DMA_IsEnabledStream(dma, slot) &&
	    !(LL_DMA_ReadReg(dma, LISR) & (DMA_LISR_TCIF0 << route->shift))) {
		ret = clear_stream(slot);
		return ret == ULMK_OK ? ULMK_ECANCELED : ret;
	}
	return ULMK_OK;
}

int dma_hw_wait(uint8_t slot, uint32_t timeout_ms, const uint8_t **rx)
{
	uint32_t errors = DMA_LISR_TEIF0 | DMA_LISR_DMEIF0 | DMA_LISR_FEIF0;
	uint32_t status;
	uint32_t bits;
	int ret;
	int ack;

	ret = ulmk_notif_wait_timeout(events[slot], 1u, &bits, timeout_ms);
	status = LL_DMA_ReadReg(dma, LISR) >> routes[slot].shift;
	if (ret == ULMK_OK && (!(status & DMA_LISR_TCIF0) || (status & errors) ||
			       LL_DMA_GetDataLength(dma, slot))) {
		ret = ULMK_ECANCELED;
	}
	/* A timeout cancels explicitly. Never reprogram a still-active stream. */
	LL_DMA_DisableStream(dma, slot);
	__DSB();
	ack = clear_stream(slot);
	if (ret != ULMK_OK) {
		return ret;
	}
	if (!dma_hw_buffer(slot)) {
		return ULMK_ECANCELED;
	}
	if (ack != ULMK_OK || !rx) {
		return ack;
	}
	*rx = buffers[slot];
	return ulmk_dcache_invalidate(buffers[slot], DMA_CACHE_LINE);
}
