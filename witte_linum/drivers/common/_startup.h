/* SPDX-License-Identifier: MIT */
#ifndef UL_LINUM_STARTUP_H
#define UL_LINUM_STARTUP_H

#include <ulmk/microkernel.h>
#include "board_config.h"

#define LINUM_START_TIMEOUT_MS	100u

/* The root is the only holder of the endpoint until this rendezvous.
 * The server must have mapped its own registers before reporting success.
 */
static inline bool report_startup(ulmk_ep_t ep, int status)
{
	ulmk_msg_t msg;
	ulmk_msg_t reply = { .words = { (uint32_t)status } };
	ulmk_tid_t sender;

	if (ulmk_ep_recv(ep, &msg, &sender) != ULMK_OK) {
		return false;
	}
	return ulmk_ep_reply(sender, &reply) == ULMK_OK && status == ULMK_OK;
}

/* A bound notification cannot be detached by irq_detach (attach only).
 * Keep it per instance across retries; never recycle a live binding.
 */
static inline ulmk_tid_t start_irq_driver(const ulmk_thread_attr_t *attr,
					 ulmk_ep_t ep, uint8_t irq, uint8_t nvic,
					 ulmk_notif_t *notif)
{
	ulmk_msg_t ready = {0};
	ulmk_tid_t tid;
	int rc;

	if (*notif == ULMK_NOTIF_INVALID) {
		*notif = ulmk_notif_create();
		if (*notif == ULMK_NOTIF_INVALID) {
			return ULMK_TID_INVALID;
		}
		rc = ulmk_irq_bind_hw(irq, *notif, 0u, ULMK_BOARD_NVIC_SRC(nvic));
		if (rc != ULMK_OK) {
			ulmk_notif_destroy(*notif);
			*notif = ULMK_NOTIF_INVALID;
			return ULMK_TID_INVALID;
		}
	}
	if (ulmk_irq_enable(irq) != ULMK_OK) {
		return ULMK_TID_INVALID;
	}
	tid = ulmk_thread_create(attr);
	if (tid != ULMK_TID_INVALID && (int32_t)tid != ULMK_EPERM) {
		rc = ulmk_ep_call_timeout(ep, &ready, LINUM_START_TIMEOUT_MS);
		if (rc == ULMK_OK) {
			if (ready.words[0] == ULMK_OK) {
				return tid;
			}
			/* A server reporting an error exits after the reply. */
		} else {
			ulmk_thread_kill(tid);
		}
	}
	ulmk_irq_disable(irq);
	return ULMK_TID_INVALID;
}

#endif
