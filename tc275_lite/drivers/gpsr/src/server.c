/* SPDX-License-Identifier: MIT */
#include <gpsr/_server.h>

ulmk_ep_t gpsr_eps[GPSR_INSTANCES];
static struct gpsr_instance instances[GPSR_INSTANCES];

ulmk_tid_t gpsr_init(uint8_t index, ulmk_tid_t client)
{
	ulmk_thread_attr_t attr = {
		.name = "gpsr", .entry = gpsr_server, .priority = 1u,
		.stack_size = 1536u, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_IRQ
	};
	ulmk_tid_t tid;

	if (index >= GPSR_INSTANCES || client == ULMK_TID_INVALID ||
	    gpsr_eps[index] != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	gpsr_eps[index] = ulmk_ep_create();
	if (gpsr_eps[index] == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	instances[index] = (struct gpsr_instance){
		.index = index, .client = client, .irq = ulmk_notif_create()
	};
	attr.arg = &instances[index];
	tid = instances[index].irq ? ulmk_thread_create(&attr) : ULMK_TID_INVALID;
	if (tid == ULMK_TID_INVALID || (int32_t)tid == ULMK_EPERM) {
		if (instances[index].irq != ULMK_NOTIF_INVALID) {
			ulmk_notif_destroy(instances[index].irq);
		}
		ulmk_ep_destroy(gpsr_eps[index]);
		gpsr_eps[index] = ULMK_EP_INVALID;
		return ULMK_TID_INVALID;
	}
	return tid;
}
