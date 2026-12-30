/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <adc/_protocol.h>
#include <ulmk/microkernel.h>
#ifdef ULMK_USERSPACE_DRIVERS
#include <ulmk/driver.h>
#endif
#include "adc_internal.h"

#define ADC_STACK		1536u
#define ADC_SRC			ULMK_BOARD_SRC_VADC_G0_SR0

ulmk_ep_t g_adc_ep __attribute__((section(".user_bss")));
static struct adc_instance instance __attribute__((section(".user_bss")));

static int start_irq(struct adc_instance *a)
{
	int rc;

	/* bind_hw cannot be detached; retry enable/spawn with the same notif. */
	if (a->notif == ULMK_NOTIF_INVALID) {
		a->notif = ulmk_notif_create();
		if (a->notif == ULMK_NOTIF_INVALID) {
			return ULMK_ENOMEM;
		}
		rc = ulmk_irq_bind_hw(ADC_SRPN, a->notif, ADC_NOTIF_BIT, ADC_SRC);
		if (rc != ULMK_OK) {
			ulmk_notif_destroy(a->notif);
			a->notif = ULMK_NOTIF_INVALID;
			return rc;
		}
	}
	return ulmk_irq_enable(ADC_SRPN);
}

ulmk_tid_t adc_init(uint8_t n)
{
	ulmk_thread_attr_t attr = {
		.name = "adc", .entry = adc_hw_entry, .arg = &instance,
		.priority = 3u, .stack_size = ADC_STACK, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
		.resource_mask = ULMK_BOARD_RESOURCE(VADC)
	};
	ulmk_tid_t tid;

	if (n != 0u || g_adc_ep != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	instance.ep = ulmk_ep_create();
	if (instance.ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	if (start_irq(&instance) != ULMK_OK) {
		ulmk_ep_destroy(instance.ep);
		return ULMK_TID_INVALID;
	}
	tid = ulmk_thread_create(&attr);
	if (tid != ULMK_TID_INVALID && (int32_t)tid != ULMK_EPERM) {
		if (adc_channel_call(instance.ep, ADC_MSG_CONFIG, 0u, NULL) == ULMK_OK) {
			g_adc_ep = instance.ep;
			return tid;
		}
		ulmk_thread_kill(tid);
	}
	ulmk_irq_disable(ADC_SRPN);
	ulmk_ep_destroy(instance.ep);
	return ULMK_TID_INVALID;
}

#ifdef ULMK_USERSPACE_DRIVERS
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
#endif
