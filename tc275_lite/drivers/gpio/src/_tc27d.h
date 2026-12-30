/* SPDX-License-Identifier: MIT */
#ifndef UL_GPIO_TC27D_H
#define UL_GPIO_TC27D_H

#include "Scu/Std/IfxScuEru.h"

struct eru_pin {
	uint8_t port;
	uint8_t pin;
	uint8_t ch;
	uint8_t sel;
};

static const struct eru_pin eru_pins[] = {
	{ 15u,  4u, 0u, 0u },
	{ 10u,  7u, 0u, 2u },
	{ 14u,  3u, 1u, 0u },
	{ 10u,  8u, 1u, 2u },
	{ 10u,  2u, 2u, 0u },
	{  2u,  1u, 2u, 1u },
	{  0u,  4u, 2u, 2u },
	{ 10u,  3u, 3u, 0u },
	{ 14u,  1u, 3u, 1u },
	{  2u,  0u, 3u, 2u },
	{ 33u,  7u, 4u, 0u },
	{ 15u,  5u, 4u, 3u },
	{ 15u,  8u, 5u, 0u },
	{ 20u,  0u, 6u, 0u },
	{ 11u, 10u, 6u, 3u },
	{ 20u,  9u, 7u, 0u },
	{ 15u,  1u, 7u, 2u },
};

static const struct eru_pin *eru_lookup(uint16_t enc)
{
	uint8_t port = (uint8_t)(enc >> 8);
	uint8_t pin = (uint8_t)(enc & 0xFFu);
	uint32_t i;

	for (i = 0u; i < (uint32_t)(sizeof(eru_pins) / sizeof(eru_pins[0]));
	     i++) {
		if (eru_pins[i].port == port && eru_pins[i].pin == pin) {
			return &eru_pins[i];
		}
	}
	return NULL;
}

static void eru_arm(const struct eru_pin *rp, uint32_t edge)
{
	IfxScuEru_InputChannel ch = (IfxScuEru_InputChannel)rp->ch;

	IfxScuEru_clearInputChannelConfiguration(ch);
	IfxScuEru_selectExternalInput(
		ch, (IfxScuEru_ExternalInputSelection)rp->sel);
	IfxScuEru_connectTrigger(ch, IfxScuEru_InputNodePointer_0);
	IfxScuEru_clearEventFlag(ch);
	IfxScuEru_enableTriggerPulse(ch);
	if (edge & GPIO_EVT_RISING) {
		IfxScuEru_enableRisingEdgeDetection(ch);
	}
	if (edge & GPIO_EVT_FALLING) {
		IfxScuEru_enableFallingEdgeDetection(ch);
	}
}

static int start_eru(void)
{
	void *base;

	base = ulmk_mem_map((void *)(uintptr_t)ULMK_DT_SCU_ERU_BASE,
			    ULMK_DT_SCU_ERU_SIZE, ULMK_PERM_READ | ULMK_PERM_WRITE,
			    ULMK_MMAP_PERIPH);
	if ((uintptr_t)base != ULMK_DT_SCU_ERU_BASE) {
		return ULMK_EPERM;
	}
	IfxScuEru_setInterruptGatingPattern(
		IfxScuEru_OutputChannel_0,
		IfxScuEru_InterruptGatingPattern_alwaysActive);
	return ulmk_irq_enable(ULMK_BOARD_IRQ_GPIO_ERU);
}

static uint32_t eru_take(uint32_t mask)
{
	uint32_t events = IfxScuEru_getAllEventFlagsStatus() & mask;
	uint32_t ch;

	for (ch = 0u; ch < 8u; ch++) {
		if (events & (1u << ch)) {
			IfxScuEru_clearEventFlag((IfxScuEru_InputChannel)ch);
		}
	}
	return events;
}

#endif
