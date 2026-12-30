/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <pinmux.h>
#include "board_ll.h"
#include "_hardware.h"
#include <dma.h>

#define ADC_DMA_WAIT_MS 100u
#define ADC_READY_MS 10u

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

static ADC_TypeDef *g_adc __attribute__((section(".user_bss")));

int adc_configure_pad(uint8_t n)
{
	pinmux_cfg_t pad = { .dir = PINMUX_DIR_ANALOG };

	if (n >= ADC_CH_MAX) {
		return ULMK_EINVAL;
	}
	pad.port = g_pads[n].port;
	pad.pin = g_pads[n].pin;
	return pinmux_config(0u, &pad);
}

int adc_prepare(ulmk_notif_t ready)
{
	uint32_t bits;
	int rc;
	int ack;

	g_adc = ulmk_mem_map_resource(ULMK_RESOURCE_ID_ADC1,
				      ULMK_PERM_READ | ULMK_PERM_WRITE);
	if (!g_adc) {
		return ULMK_ENOMEM;
	}
	LL_ADC_SetCommonClock(ADC12_COMMON, LL_ADC_CLOCK_SYNC_PCLK_DIV2);
	LL_ADC_DisableDeepPowerDown(g_adc);
	LL_ADC_EnableInternalRegulator(g_adc);
	/* Regulator startup requires at least 10 us before enabling the ADC. */
	rc = ulmk_sleep_ms(1u);
	if (rc != ULMK_OK) {
		return rc;
	}
	LL_ADC_SetResolution(g_adc, LL_ADC_RESOLUTION_16B);
	LL_ADC_REG_SetDataTransferMode(g_adc, LL_ADC_REG_DMA_TRANSFER_LIMITED);
	LL_ADC_ClearFlag_ADRDY(g_adc);
	LL_ADC_EnableIT_ADRDY(g_adc);
	LL_ADC_Enable(g_adc);
	rc = ulmk_notif_wait_timeout(ready, 1u, &bits, ADC_READY_MS);
	LL_ADC_DisableIT_ADRDY(g_adc);
	if (rc == ULMK_OK && !LL_ADC_IsActiveFlag_ADRDY(g_adc)) {
		rc = ULMK_ETIMEOUT;
	}
	LL_ADC_ClearFlag_ADRDY(g_adc);
	ack = ulmk_irq_ack(ULMK_BOARD_IRQ_ADC);
	return rc != ULMK_OK ? rc : ack;
}

int adc_one_shot(uint8_t n, uint16_t *out)
{
	uint32_t channel;
	uint8_t raw[2];
	int ret;

	/* DMA timeout stops the stream, not the converter. Never arm a new
	 * destination while the previous trigger can still produce data. */
	if (LL_ADC_REG_IsConversionOngoing(g_adc)) {
		return ULMK_ETIMEOUT;
	}
	if (LL_ADC_IsActiveFlag_EOC(g_adc)) {
		(void)LL_ADC_REG_ReadConversionData32(g_adc);
	}
	ret = adc_configure_pad(n);
	if (ret != ULMK_OK) {
		return ret;
	}
	channel = __LL_ADC_DECIMAL_NB_TO_CHANNEL(g_pads[n].channel);
	LL_ADC_SetChannelPreselection(g_adc, channel);
	LL_ADC_SetChannelSamplingTime(g_adc, channel, LL_ADC_SAMPLINGTIME_810CYCLES_5);
	LL_ADC_REG_SetSequencerRanks(g_adc, LL_ADC_REG_RANK_1, channel);
	ret = dma_arm(ULMK_BOARD_DMA_SLOT_ADC,
		      LL_ADC_DMA_GetRegAddr(ADC1, LL_ADC_DMA_REG_REGULAR_DATA), NULL, 2u);
	if (ret != ULMK_OK) {
		return ret;
	}
	__DSB();
	LL_ADC_REG_StartConversion(g_adc);
	ret = dma_wait(ULMK_BOARD_DMA_SLOT_ADC, raw, 2u, ADC_DMA_WAIT_MS);
	if (ret == ULMK_OK) {
		*out = (uint16_t)raw[0] | ((uint16_t)raw[1] << 8);
	}
	return ret;
}
