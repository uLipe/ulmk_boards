/* SPDX-License-Identifier: MIT */
#include <pinmux.h>
#include <pwm.h>
#include "board_ll.h"
#include "../../../../common/pwm/_hardware.h"

struct timer_route {
	uintptr_t base;
	size_t size;
	uint32_t channel;
	pinmux_cfg_t pad;
};

const struct pwm_caps pwm_caps = {
	.clock_hz = ULMK_BOARD_PWM_TIM_CLK_HZ,
	.prescaler = true,
};

static const struct timer_route routes[PWM_MAX_CH] = {
	[ULMK_BOARD_PWM_BACKLIGHT] = {
		.base = ULMK_DT_TIM12_BASE, .size = ULMK_DT_TIM12_SIZE,
		.channel = LL_TIM_CHANNEL_CH1,
		.pad = { .port = 7u, .pin = 6u, .dir = PINMUX_DIR_OUT, .alt = 2u },
	},
	[ULMK_BOARD_PWM_BUZZER] = {
		.base = ULMK_DT_TIM4_BASE, .size = ULMK_DT_TIM4_SIZE,
		.channel = LL_TIM_CHANNEL_CH2,
		.pad = { .port = 1u, .pin = 7u, .dir = PINMUX_DIR_OUT, .alt = 2u },
	},
};

static TIM_TypeDef *timers[PWM_MAX_CH] __attribute__((section(".user_bss")));

int pwm_hw_init(void)
{
	uint8_t n;

	for (n = 0u; n < PWM_MAX_CH; n++) {
		timers[n] = ulmk_mem_map((void *)routes[n].base, routes[n].size,
					 ULMK_PERM_READ | ULMK_PERM_WRITE,
					 ULMK_MMAP_PERIPH);
		if (!timers[n]) {
			return ULMK_ENOMEM;
		}
	}
	return ULMK_OK;
}

void pwm_hw_duty(uint8_t n, uint16_t active)
{
	if (routes[n].channel == LL_TIM_CHANNEL_CH1) {
		LL_TIM_OC_SetCompareCH1(timers[n], active);
	} else {
		LL_TIM_OC_SetCompareCH2(timers[n], active);
	}
}

void pwm_hw_enable(uint8_t n, bool on, uint16_t active)
{
	TIM_TypeDef *tim = timers[n];

	if (on) {
		pwm_hw_duty(n, active);
		LL_TIM_GenerateEvent_UPDATE(tim);
		LL_TIM_CC_EnableChannel(tim, routes[n].channel);
		LL_TIM_EnableCounter(tim);
	} else {
		LL_TIM_CC_DisableChannel(tim, routes[n].channel);
		LL_TIM_DisableCounter(tim);
	}
}

int pwm_hw_configure(uint8_t n, uint16_t prescaler, uint16_t period)
{
	TIM_TypeDef *tim = timers[n];
	uint32_t channel = routes[n].channel;
	int rc;

	rc = pinmux_config(0u, &routes[n].pad);
	if (rc != ULMK_OK) {
		return rc;
	}
	pwm_hw_enable(n, false, 0u);
	LL_TIM_SetPrescaler(tim, prescaler);
	LL_TIM_SetAutoReload(tim, period - 1u);
	LL_TIM_SetCounterMode(tim, LL_TIM_COUNTERMODE_UP);
	LL_TIM_OC_SetMode(tim, channel, LL_TIM_OCMODE_PWM1);
	LL_TIM_OC_SetPolarity(tim, channel, LL_TIM_OCPOLARITY_HIGH);
	LL_TIM_OC_EnablePreload(tim, channel);
	LL_TIM_EnableARRPreload(tim);
	pwm_hw_duty(n, 0u);
	LL_TIM_GenerateEvent_UPDATE(tim);
	return ULMK_OK;
}
