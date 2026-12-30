/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/microkernel.h>
#ifdef ULMK_USERSPACE_DRIVERS
#include <ulmk/driver.h>
#include "../../../../common/_caps.h"
#define ADC_MSG_CAPS		3u
#endif
#include "adc_internal.h"
#include "_tc27d.h"

#define ADC_STACK		1536u
#define ADC_NOTIF_BIT		0u
#define ADC_SRPN		ULMK_BOARD_IRQ_VADC_G0
#define ADC_SRC			ULMK_BOARD_SRC_VADC_G0_SR0
#define ADC_TIMEOUT_MS		10u

struct adc_instance {
	ulmk_ep_t ep;
	ulmk_notif_t notif;
};

struct adc_state {
	ulmk_notif_t notif;
	struct converter adc;
	bool ready;
	bool pending;
};

ulmk_ep_t g_adc_ep __attribute__((section(".user_bss")));
static struct adc_instance instance __attribute__((section(".user_bss")));

static int finish(struct adc_state *a, uint16_t *sample)
{
	uint32_t bits;
	bool valid;
	int rc;

	rc = ulmk_notif_wait_timeout(a->notif, 1u << ADC_NOTIF_BIT, &bits, ADC_TIMEOUT_MS);
	if (rc != ULMK_OK) {
		return rc;
	}
	valid = conversion_result(&a->adc, sample);
	a->pending = !valid;
	rc = ulmk_irq_ack(ADC_SRPN);
	if (rc != ULMK_OK) {
		return rc;
	}
	return valid ? ULMK_OK : ULMK_ETIMEOUT;
}

static int convert_once(struct adc_state *a, uint16_t *sample)
{
	uint16_t discard;
	int rc;

	/* A timeout cannot cancel a conversion already in the arbiter.
	 * Consume its late result before issuing another trigger. */
	if (a->pending) {
		rc = finish(a, &discard);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	result_clear(&a->adc);
	rc = ulmk_irq_ack(ADC_SRPN);
	if (rc != ULMK_OK) {
		return rc;
	}
	a->pending = true;
	conversion_start(&a->adc);
	return finish(a, sample);
}

static ulmk_msg_t handle(struct adc_state *a, const ulmk_msg_t *msg)
{
	uint16_t sample = 0u;
	int rc = ULMK_OK;

#ifdef ULMK_USERSPACE_DRIVERS
	if (msg->label == ADC_MSG_CAPS) {
		return adc_caps_reply(1u, 12u, ULMK_BOARD_VADC_VAREF_MV);
	}
#endif
	if (!adc_valid(msg)) {
		return adc_reply(ULMK_EINVAL, 0u);
	}
	if (!a->ready) {
		rc = converter_init(&a->adc);
		if (rc != ULMK_OK) {
			return adc_reply(rc, 0u);
		}
		a->ready = true;
	}
	if (msg->label == ADC_MSG_READ) {
		rc = convert_once(a, &sample);
	}
	return adc_reply(rc, rc == ULMK_OK ? sample : 0u);
}

static void adc_server(void *arg)
{
	const struct adc_instance *a = arg;
	struct adc_state state = { .notif = a->notif };
	ulmk_msg_t msg;
	ulmk_msg_t reply;
	ulmk_tid_t sender;

	for (;;) {
		if (ulmk_ep_recv(a->ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		reply = handle(&state, &msg);
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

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
		.name = "adc", .entry = adc_server, .arg = &instance,
		.priority = 3u, .stack_size = ADC_STACK, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
		.resource_mask = ULMK_BOARD_RESOURCE(VADC)
	};
	ulmk_msg_t ready = adc_request(ADC_MSG_CONFIG);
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
		if (ulmk_ep_call(instance.ep, &ready) == ULMK_OK &&
		    adc_result(&ready, NULL) == ULMK_OK) {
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
