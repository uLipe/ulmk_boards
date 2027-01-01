/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <dma.h>
#include <pinmux.h>
#include "board_ll.h"
#include "_hardware.h"

#define ADC_DMA_WAIT_MS 100u
#define ADC_READY_MS 10u

/* doc:start pads */
struct adc_pad {
	uint8_t port;
	uint8_t pin;
	uint8_t channel;
};

static const struct adc_pad g_pads[ADC_CH_MAX] = {
	{ 0u, 3u, ULMK_BOARD_ADC_CH0 }, { 0u, 4u, ULMK_BOARD_ADC_CH1 },
	{ 0u, 6u, ULMK_BOARD_ADC_CH2 }, { 1u, 0u, ULMK_BOARD_ADC_CH3 },
	{ 1u, 1u, ULMK_BOARD_ADC_CH4 }, { 8u, 0u, ULMK_BOARD_ADC_CH5 },
	{ 8u, 5u, ULMK_BOARD_ADC_CH6 }, { 7u, 2u, ULMK_BOARD_ADC_CH7 },
	{ 7u, 3u, ULMK_BOARD_ADC_CH8 }, { 8u, 6u, ULMK_BOARD_ADC_CH9 },
};

int adc_hw_configure(struct adc_hw *hw, uint8_t n)
{
	pinmux_cfg_t pad = { .dir = PINMUX_DIR_ANALOG };

	(void)hw;
	pad.port = g_pads[n].port;
	pad.pin = g_pads[n].pin;
	return pinmux_config(0u, &pad);
}
/* doc:end pads */

/* doc:start prepare */
int adc_prepare(struct adc_hw *hw, ulmk_notif_t ready)
{
	ADC_TypeDef *adc;
	uint32_t bits;
	int rc;
	int ack;

	adc = ulmk_mem_map_resource(ULMK_RESOURCE_ID_ADC1,
				    ULMK_PERM_READ | ULMK_PERM_WRITE);
	if (!adc) {
		return ULMK_ENOMEM;
	}
	hw->regs = adc;
	LL_ADC_SetCommonClock(ADC12_COMMON, LL_ADC_CLOCK_SYNC_PCLK_DIV2);
	LL_ADC_DisableDeepPowerDown(adc);
	LL_ADC_EnableInternalRegulator(adc);
	/* Regulator startup requires at least 10 us before enabling the ADC. */
	rc = ulmk_sleep_ms(1u);
	if (rc != ULMK_OK) {
		return rc;
	}
	LL_ADC_SetResolution(adc, LL_ADC_RESOLUTION_16B);
	LL_ADC_REG_SetDataTransferMode(adc, LL_ADC_REG_DMA_TRANSFER_LIMITED);
	LL_ADC_ClearFlag_ADRDY(adc);
	LL_ADC_EnableIT_ADRDY(adc);
	LL_ADC_Enable(adc);
	rc = ulmk_notif_wait_timeout(ready, 1u, &bits, ADC_READY_MS);
	LL_ADC_DisableIT_ADRDY(adc);
	if (rc == ULMK_OK && !LL_ADC_IsActiveFlag_ADRDY(adc)) {
		rc = ULMK_ETIMEOUT;
	}
	LL_ADC_ClearFlag_ADRDY(adc);
	ack = ulmk_irq_ack(ULMK_BOARD_IRQ_ADC);
	return rc != ULMK_OK ? rc : ack;
}
/* doc:end prepare */

/* doc:start convert */
int adc_hw_drain(struct adc_hw *hw)
{
	ADC_TypeDef *adc = hw->regs;

	/* DMA timeout stops the stream, not the converter. Never arm a new
	 * destination while the previous trigger can still produce data. */
	if (LL_ADC_REG_IsConversionOngoing(adc)) {
		return ULMK_ETIMEOUT;
	}
	if (LL_ADC_IsActiveFlag_EOC(adc)) {
		(void)LL_ADC_REG_ReadConversionData32(adc);
	}
	return ULMK_OK;
}

int adc_hw_convert(struct adc_hw *hw, uint8_t n, uint16_t *out)
{
	ADC_TypeDef *adc = hw->regs;
	uint32_t channel;
	uint8_t raw[2];
	int ret;

	channel = __LL_ADC_DECIMAL_NB_TO_CHANNEL(g_pads[n].channel);
	LL_ADC_SetChannelPreselection(adc, channel);
	LL_ADC_SetChannelSamplingTime(adc, channel, LL_ADC_SAMPLINGTIME_810CYCLES_5);
	LL_ADC_REG_SetSequencerRanks(adc, LL_ADC_REG_RANK_1, channel);
	ret = dma_arm(ULMK_BOARD_DMA_SLOT_ADC,
		      LL_ADC_DMA_GetRegAddr(ADC1, LL_ADC_DMA_REG_REGULAR_DATA), NULL, 2u);
	if (ret != ULMK_OK) {
		return ret;
	}
	__DSB();
	LL_ADC_REG_StartConversion(adc);
	ret = dma_wait(ULMK_BOARD_DMA_SLOT_ADC, raw, 2u, ADC_DMA_WAIT_MS);
	if (ret == ULMK_OK) {
		*out = (uint16_t)raw[0] | ((uint16_t)raw[1] << 8);
	}
	return ret;
}
/* doc:end convert */
