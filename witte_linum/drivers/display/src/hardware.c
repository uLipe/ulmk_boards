/* SPDX-License-Identifier: MIT */
/* STM32H7 LTDC: Cube has no LL for LTDC, so use CMSIS for its registers. */
#include <display.h>
#include <pinmux.h>
#include "board_cache.h"
#include "board_ll.h"
#include "../../common/_gpio_port.h"
#include "_hardware.h"

#define LTDC_AF			14u
#define LTDC_PF_RGB565		2u
#define LTDC_NOTIF_VSYNC	0u
#define LTDC_VSYNC_MS		100u

/* Panel timings from dts/zephyr.dts, all signals active-low. */
#define LTDC_HSYNC		0u
#define LTDC_VSYNC		0u
#define LTDC_HBP		160u
#define LTDC_VBP		23u
#define LTDC_HFP		160u
#define LTDC_VFP		12u
#define LTDC_ACC_HBP		(LTDC_HBP + LTDC_HSYNC)
#define LTDC_ACC_VBP		(LTDC_VBP + LTDC_VSYNC)
#define LTDC_ACC_ACTIVE_W	(LTDC_ACC_HBP + DISPLAY_W)
#define LTDC_ACC_ACTIVE_H	(LTDC_ACC_VBP + DISPLAY_H)
#define LTDC_TOTAL_W		(LTDC_ACC_ACTIVE_W + LTDC_HFP - 1u)
#define LTDC_TOTAL_H		(LTDC_ACC_ACTIVE_H + LTDC_VFP - 1u)

static int ltdc_pinmux(struct screen_hw *hw)
{
	static const uint16_t masks[] = {
		[8] = LL_GPIO_PIN_9 | LL_GPIO_PIN_10 | LL_GPIO_PIN_14 | LL_GPIO_PIN_15,
		[9] = 0xffffu,
		[10] = 0xffu,
	};
	struct gpio_ports ports = {0};
	pinmux_cfg_t cfg = { .dir = PINMUX_DIR_OUT, .alt = LTDC_AF };
	int rc;

	for (cfg.port = 8u; cfg.port <= 10u; cfg.port++) {
		for (cfg.pin = 0u; cfg.pin < 16u; cfg.pin++) {
			if (!(masks[cfg.port] & (1u << cfg.pin))) {
				continue;
			}
			rc = pinmux_config(0u, &cfg);
			if (rc != ULMK_OK) {
				return rc;
			}
		}
	}
	cfg.port = ULMK_BOARD_DISP_ON_PORT;
	cfg.pin = ULMK_BOARD_DISP_ON_PIN;
	cfg.alt = PINMUX_ALT_GPIO;
	rc = pinmux_config(0u, &cfg);
	if (rc != ULMK_OK) {
		return rc;
	}
	hw->gpio = gpio_port(&ports, cfg.port);
	return hw->gpio ? ULMK_OK : ULMK_ENOMEM;
}

int display_hw_blank(struct screen_hw *hw, bool blank)
{
	uint32_t pin = 1u << ULMK_BOARD_DISP_ON_PIN;

	if (blank) {
		LL_GPIO_ResetOutputPin(hw->gpio, pin);
	} else {
		LL_GPIO_SetOutputPin(hw->gpio, pin);
	}
	return ULMK_OK;
}

static void ltdc_layer1_cfg(LTDC_TypeDef *ltdc, uint32_t fb_addr)
{
	uint32_t pitch = DISPLAY_W * DISPLAY_BPP;
	uint32_t ahbp = (ltdc->BPCR & LTDC_BPCR_AHBP_Msk) >> LTDC_BPCR_AHBP_Pos;
	uint32_t avbp = (ltdc->BPCR & LTDC_BPCR_AVBP_Msk) >> LTDC_BPCR_AVBP_Pos;

	LTDC_Layer1->WHPCR = ((DISPLAY_W + ahbp) << LTDC_LxWHPCR_WHSPPOS_Pos) |
			     ((ahbp + 1u) << LTDC_LxWHPCR_WHSTPOS_Pos);
	LTDC_Layer1->WVPCR = ((DISPLAY_H + avbp) << LTDC_LxWVPCR_WVSPPOS_Pos) |
			     ((avbp + 1u) << LTDC_LxWVPCR_WVSTPOS_Pos);
	LTDC_Layer1->PFCR = LTDC_PF_RGB565;
	LTDC_Layer1->CFBAR = fb_addr;
	/* H7 CFBLL is active_width_bytes + 7, not +3 as on F4/U5. */
	LTDC_Layer1->CFBLR = (pitch << LTDC_LxCFBLR_CFBP_Pos) |
			     ((pitch + 7u) << LTDC_LxCFBLR_CFBLL_Pos);
	LTDC_Layer1->CFBLNR = DISPLAY_H;
	LTDC_Layer1->CACR = 0xFFu;
	LTDC_Layer1->DCCR = 0u;
	LTDC_Layer1->BFCR = (5u << LTDC_LxBFCR_BF1_Pos) | 6u;
	LTDC_Layer1->CR = LTDC_LxCR_LEN;
}

static int ltdc_start(LTDC_TypeDef *ltdc)
{
	volatile uint16_t *fb = (volatile uint16_t *)(uintptr_t)ULMK_BOARD_SDRAM_BASE;
	uint32_t n;
	int rc;

	ltdc->GCR = 0u;
	LTDC_Layer2->CR = 0u;
	ltdc->SSCR = (LTDC_HSYNC << LTDC_SSCR_HSW_Pos) |
		       (LTDC_VSYNC << LTDC_SSCR_VSH_Pos);
	ltdc->BPCR = (LTDC_ACC_HBP << LTDC_BPCR_AHBP_Pos) |
		       (LTDC_ACC_VBP << LTDC_BPCR_AVBP_Pos);
	ltdc->AWCR = (LTDC_ACC_ACTIVE_W << LTDC_AWCR_AAW_Pos) |
		       (LTDC_ACC_ACTIVE_H << LTDC_AWCR_AAH_Pos);
	ltdc->TWCR = (LTDC_TOTAL_W << LTDC_TWCR_TOTALW_Pos) |
		       (LTDC_TOTAL_H << LTDC_TWCR_TOTALH_Pos);
	ltdc->BCCR = 0x00FFFFFFu;
	ltdc->IER = 0u;
	ltdc->LIPCR = 0u;

	/* Both buffers must be coherent before the first partial redraw. */
	for (n = 0u; n < 2u * DISPLAY_FB_BYTES / sizeof(*fb); n++) {
		fb[n] = 0u;
	}
	__DSB();
	rc = board_dcache_clean_invalidate((void *)fb, 2u * DISPLAY_FB_BYTES);
	if (rc != ULMK_OK) {
		return rc;
	}
	ltdc_layer1_cfg(ltdc, ULMK_BOARD_SDRAM_BASE);
	ltdc->SRCR = LTDC_SRCR_IMR;
	ltdc->GCR = LTDC_GCR_LTDCEN;
	return ULMK_OK;
}

int display_hw_init(struct screen_hw *hw)
{
	uint32_t rw = ULMK_PERM_READ | ULMK_PERM_WRITE;
	int rc;

	hw->ltdc = ulmk_mem_map_resource(ULMK_RESOURCE_ID_LTDC, rw);
	if (!hw->ltdc || !ulmk_mem_map_resource(ULMK_RESOURCE_ID_SDRAM, rw)) {
		return ULMK_ENOMEM;
	}
	rc = ltdc_pinmux(hw);
	if (rc != ULMK_OK) {
		return rc;
	}
	return ltdc_start(hw->ltdc);
}

int display_hw_write(struct screen_hw *hw, uint32_t back, uint16_t x, uint16_t y,
		     const uint16_t *pixels, uint16_t count)
{
	uint16_t *fb = (uint16_t *)(uintptr_t)back;
	uint32_t offset = (uint32_t)y * DISPLAY_W + x;
	uint16_t i;

	(void)hw;
	for (i = 0u; i < count; i++) {
		fb[offset + i] = pixels[i];
	}
	return ULMK_OK;
}

int display_hw_present(struct screen_hw *hw, uint32_t addr)
{
	LTDC_TypeDef *ltdc = hw->ltdc;
	uint32_t bits;
	int rc;
	int ack;

	/* Program shadow CFBAR, then wait for line 0 following the reload. */
	LTDC_Layer1->CFBAR = addr;
	ltdc->SRCR = LTDC_SRCR_VBR;
	__DSB();
	ltdc->ICR = LTDC_ICR_CLIF;
	rc = ulmk_irq_ack(ULMK_BOARD_IRQ_LTDC);
	if (rc != ULMK_OK) {
		return rc;
	}
	ltdc->IER |= LTDC_IER_LIE;
	rc = ulmk_notif_wait_timeout(hw->vsync, 1u << LTDC_NOTIF_VSYNC,
				     &bits, LTDC_VSYNC_MS);
	ltdc->IER &= ~LTDC_IER_LIE;
	if (rc == ULMK_OK && !(ltdc->ISR & LTDC_ISR_LIF)) {
		rc = ULMK_ETIMEOUT;
	}
	ltdc->ICR = LTDC_ICR_CLIF;
	ack = ulmk_irq_ack(ULMK_BOARD_IRQ_LTDC);
	return rc == ULMK_OK ? ack : rc;
}
