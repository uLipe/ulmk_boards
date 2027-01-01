/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#ifdef ULMK_USERSPACE_DRIVERS
#include <ulmk/driver.h>
#endif
#include <dma.h>
#include "_hardware.h"
#include "adc_internal.h"
#include "../../common/_startup.h"

#define ADC_STACK_SIZE 2048u

ulmk_ep_t g_adc_ep;
static ulmk_notif_t ready_irq __attribute__((section(".user_bss")));

/* doc:start entry */
static void adc_hw_entry(void *arg)
{
	static const ulmk_adc_caps_t caps = {
		.channels = ADC_CH_MAX, .resolution_bits = 16u,
	};
	ulmk_ep_t ep = (ulmk_ep_t)(uintptr_t)arg;
	struct adc_hw hw;

	if (!report_startup(ep, adc_prepare(&hw, ready_irq))) {
		ulmk_thread_exit();
	}
	adc_serve(ep, &hw, &caps);
}
/* doc:end entry */

/* doc:start start */
ulmk_tid_t adc_init(uint8_t n)
{
	ulmk_thread_attr_t attr = {0};
	ulmk_tid_t tid;
	ulmk_ep_t ep;
	int ret;

	if (n != 0u || g_adc_ep != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	if (dma_init() == ULMK_TID_INVALID) {
		return ULMK_TID_INVALID;
	}
	ret = dma_channel_open(ULMK_BOARD_DMA_SLOT_ADC, ULMK_BOARD_DMAMUX_ADC1,
			       DMA_FLAG_PSIZE_16 | DMA_FLAG_MSIZE_16);
	if (ret != ULMK_OK) {
		return ULMK_TID_INVALID;
	}

	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		dma_channel_close(ULMK_BOARD_DMA_SLOT_ADC);
		return ULMK_TID_INVALID;
	}
	attr.name = "adc";
	attr.entry = adc_hw_entry;
	attr.arg = (void *)(uintptr_t)ep;
	attr.priority = 2u;
	attr.stack_size = ADC_STACK_SIZE;
	attr.privilege = ULMK_PRIV_DRIVER;
	attr.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ;
	attr.resource_mask = ULMK_BOARD_RESOURCE(ADC1);
	tid = start_irq_driver(&attr, ep, ULMK_BOARD_IRQ_ADC, ULMK_BOARD_NVIC_ADC,
			       &ready_irq);
	if (tid == ULMK_TID_INVALID) {
		ulmk_ep_destroy(ep);
		dma_channel_close(ULMK_BOARD_DMA_SLOT_ADC);
		return tid;
	}
	g_adc_ep = ep;
	return tid;
}
/* doc:end start */

#ifdef ULMK_USERSPACE_DRIVERS
/* doc:start binding */
int ulmk_start_adc(const struct ulmk_device_desc *desc, const ulmk_boot_info_t *info,
		   struct ulmk_device_binding *out)
{
	ulmk_tid_t tid;

	(void)info;
	if (desc->instance != 0u) {
		return ULMK_EINVAL;
	}
	tid = adc_init(desc->instance);
	if (tid == ULMK_TID_INVALID) {
		return ULMK_ESRCH;
	}
	out->server = tid;
	out->ep = g_adc_ep;
	return ULMK_OK;
}
/* doc:end binding */
#endif
