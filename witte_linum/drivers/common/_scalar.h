/* SPDX-License-Identifier: MIT */
#ifndef UL_LINUM_SCALAR_H
#define UL_LINUM_SCALAR_H

#include <ulmk/microkernel.h>

/* ADC, digital I/O and UART share the status + optional scalar reply ABI.
 * Do not copy the request value out when an IPC or device operation fails.
 */
static inline ulmk_msg_t scalar_request(uint32_t op, uint32_t value)
{
	return (ulmk_msg_t){ .label = op, .words = { value } };
}

static inline uint32_t scalar_argument(const ulmk_msg_t *msg)
{
	return msg->words[0];
}

static inline ulmk_msg_t scalar_reply(int status, uint32_t value)
{
	return (ulmk_msg_t){ .words = { (uint32_t)status, value } };
}

static inline int scalar_call(ulmk_ep_t ep, ulmk_msg_t *msg, uint32_t *out)
{
	int rc;

	if (ep == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	rc = ulmk_ep_call(ep, msg);
	if (rc == ULMK_OK) {
		rc = (int32_t)msg->words[0];
	}
	if (rc == ULMK_OK && out) {
		*out = msg->words[1];
	}
	return rc;
}

#endif
