/* SPDX-License-Identifier: MIT */
#ifndef UL_ADC_TC27D_H
#define UL_ADC_TC27D_H

#include <adc.h>
#include "IfxVadc_reg.h"
#include "Vadc/Std/IfxVadc.h"

_Static_assert(ADC_MAX == 1 && ULMK_BOARD_ADC0_GROUP == 0 &&
	       ULMK_BOARD_ADC0_CHANNEL == 0, "only AN0 -> G0RES0 -> G0SR0 wired");

struct converter {
	Ifx_VADC_G *group;
};

static int converter_init(struct converter *adc)
{
	Ifx_VADC *vadc;
	Ifx_VADC_G *g;
	const IfxVadc_ChannelId cid = ULMK_BOARD_ADC0_CHANNEL;
	const IfxVadc_ChannelResult result = ULMK_BOARD_ADC0_CHANNEL;

	vadc = ulmk_mem_map((void *)(uintptr_t)ULMK_DT_VADC_BASE, ULMK_DT_VADC_SIZE,
			    ULMK_PERM_READ | ULMK_PERM_WRITE, ULMK_MMAP_PERIPH);
	if (!vadc) {
		return ULMK_ENOMEM;
	}
	g = &vadc->G[ULMK_BOARD_ADC0_GROUP];
	IfxVadc_setAnalogConvertControl(g, IfxVadc_AnalogConverterMode_normalOperation);
	/* setArbiterPriority is out-of-line; setGroupSampleTime uses floating
	 * point and a clock estimate. Preserve the kit's queue and STCS code. */
	g->ARBPR.B.PRIO0 = IfxVadc_RequestSlotPriority_low;
	g->ARBPR.B.CSM0 = 0u;
	g->ARBPR.B.ASEN0 = 1u;
	IfxVadc_setGroupResolution(g, 0u, IfxVadc_ChannelResolution_12bit);
	g->ICLASS[0].B.STCS = 5u;
	IfxVadc_setQueueSlotGatingConfig(g, IfxVadc_GatingSource_0, IfxVadc_GatingMode_always);
	IfxVadc_disableQueueSlotExternalTrigger(g);
	IfxVadc_setGroupPriorityChannel(g, cid);
	IfxVadc_setChannelInputClass(g, cid, IfxVadc_InputClasses_group0);
	IfxVadc_storeGroupResult(g, cid, result);
	IfxVadc_setResultNodeEventPointer0(g, IfxVadc_SrcNr_group0, result);
	IfxVadc_enableServiceRequest(g, result);
	adc->group = g;
	return ULMK_OK;
}

static void result_clear(struct converter *adc)
{
	/* IfxVadc_clearAllResultRequests would also clear other channels. */
	adc->group->REFCLR.U = 1u << ULMK_BOARD_ADC0_CHANNEL;
}

static void conversion_start(struct converter *adc)
{
	IfxVadc_clearQueue(adc->group, TRUE);
	IfxVadc_addToQueue(adc->group, ULMK_BOARD_ADC0_CHANNEL, 0u);
	IfxVadc_startQueue(adc->group);
}

static bool conversion_result(struct converter *adc, uint16_t *sample)
{
	/* Reading RES clears VF. Both fields must come from the same read. */
	Ifx_VADC_RES res = IfxVadc_getResult(adc->group, ULMK_BOARD_ADC0_CHANNEL);

	result_clear(adc);
	if (!res.B.VF) {
		return false;
	}
	*sample = (uint16_t)res.B.RESULT;
	return true;
}

#endif
