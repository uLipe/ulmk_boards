/* SPDX-License-Identifier: MIT */
#include <pinmux.h>
#include <pwm.h>
#include "IfxGtm_reg.h"
#include "Gtm/Std/IfxGtm_Tom.h"
#include "../../../../common/pwm/_hardware.h"

struct tom_route {
	pinmux_cfg_t pad;
	uint8_t channel;
	uint8_t tout;
};

const struct pwm_caps pwm_caps __attribute__((section(".rodata.pwm_caps"))) = {
	.clock_hz = ULMK_BOARD_FGTM_HZ / 16u, /* CMU FXCLK1 */
	.default_hz = 1000u,
	.clamp_duty = true,
};

static const struct tom_route routes[PWM_MAX_CH]
	__attribute__((section(".rodata.pwm_routes"))) = {
	{
		.pad = { .port = ULMK_BOARD_PWM0_PORT, .pin = ULMK_BOARD_PWM0_PIN,
			 .dir = PINMUX_DIR_OUT, .alt = ULMK_BOARD_PWM0_ALT },
		.channel = ULMK_BOARD_PWM0_TOM_CH, .tout = ULMK_BOARD_PWM0_TOUT,
	},
	{
		.pad = { .port = ULMK_BOARD_PWM1_PORT, .pin = ULMK_BOARD_PWM1_PIN,
			 .dir = PINMUX_DIR_OUT, .alt = ULMK_BOARD_PWM1_ALT },
		.channel = ULMK_BOARD_PWM1_TOM_CH, .tout = ULMK_BOARD_PWM1_TOUT,
	},
};

static Ifx_GTM *gtm __attribute__((section(".user_bss")));

int pwm_hw_init(void)
{
	gtm = ulmk_mem_map((void *)(uintptr_t)ULMK_DT_GTM_BASE, ULMK_DT_GTM_SIZE,
			   ULMK_PERM_READ | ULMK_PERM_WRITE, ULMK_MMAP_PERIPH);
	if (!gtm) {
		return ULMK_ENOMEM;
	}
	/* Cmu_setGclkFrequency uses privileged watchdog APIs; fixed 1:1 here. */
	gtm->CMU.GCLK_NUM.U = 1u;
	gtm->CMU.GCLK_NUM.U = 1u;
	gtm->CMU.GCLK_DEN.U = 1u;
	gtm->CMU.CLK_EN.U = (uint32_t)IfxGtm_FeatureControl_enable
			    << IFX_GTM_CMU_CLK_EN_EN_FXCLK_OFF;
	return ULMK_OK;
}

void pwm_hw_duty(uint8_t n, uint16_t active)
{
	IfxGtm_Tom_Ch ch = routes[n].channel;

	IfxGtm_Tom_Ch_setCompareOneShadow(&gtm->TOM[0], ch, active);
	IfxGtm_Tom_Ch_setCompareOne(&gtm->TOM[0], ch, active);
}

void pwm_hw_enable(uint8_t n, bool on, uint16_t active)
{
	IfxGtm_Tom_Ch ch = routes[n].channel;
	Ifx_GTM_TOM *tom = &gtm->TOM[0];
	Ifx_GTM_TOM_TGC *tgc = IfxGtm_Tom_Ch_getTgcPointer(tom, ch / 8u);

	pwm_hw_duty(n, active);
	if (on) {
		IfxGtm_Tom_Ch_setCounterValue(tom, ch, 0u);
	}
	IfxGtm_Tom_Tgc_enableChannel(tgc, ch, on, TRUE);
	IfxGtm_Tom_Tgc_enableChannelOutput(tgc, ch, on, TRUE);
	IfxGtm_Tom_Tgc_trigger(tgc);
}

int pwm_hw_configure(uint8_t n, uint16_t prescaler, uint16_t period)
{
	const struct tom_route *route = &routes[n];
	IfxGtm_Tom_Ch ch = route->channel;
	Ifx_GTM_TOM *tom = &gtm->TOM[0];
	Ifx_GTM_TOM_TGC *tgc = IfxGtm_Tom_Ch_getTgcPointer(tom, ch / 8u);
	uint32_t shift = IFXGTM_TOM_TGC_CHANNEL_SHIFT(ch,
				IFX_GTM_TOM_TGC0_GLB_CTRL_UPEN_CTRL0_OFF);
	int rc;

	(void)prescaler;
	rc = pinmux_config(0u, &route->pad);
	if (rc != ULMK_OK) {
		return rc;
	}
	/* ToutSel_a. The iLLD pin helper would also program the port. */
	gtm->INOUTSEL.T.OUTSEL[route->tout / 16u].U &=
		~(IFX_GTM_INOUTSEL_T_OUTSEL_SEL0_MSK << (2u * (route->tout % 16u)));
	pwm_hw_enable(n, false, 0u);
	IfxGtm_Tom_Ch_setClockSource(tom, ch, IfxGtm_Tom_Ch_ClkSrc_cmuFxclk1);
	IfxGtm_Tom_Ch_setResetSource(tom, ch, IfxGtm_Tom_Ch_ResetEvent_onCm0);
	IfxGtm_Tom_Ch_setSignalLevel(tom, ch, Ifx_ActiveState_low);
	/* enableChannelUpdate needs the out-of-line iLLD feature builder. */
	IfxGtm_Tom_Tgc_writeGlobalControl(tgc, (uint32_t)IfxGtm_FeatureControl_enable << shift);
	IfxGtm_Tom_Ch_setCompare(tom, ch, period, 0u);
	IfxGtm_Tom_Ch_setCompareShadow(tom, ch, period, 0u);
	return ULMK_OK;
}
