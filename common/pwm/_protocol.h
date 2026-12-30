/* SPDX-License-Identifier: MIT */
#ifndef UL_PWM_PROTOCOL_H
#define UL_PWM_PROTOCOL_H

#include <pwm.h>

#define PWM_MSG_CONFIG	1u
#define PWM_MSG_DUTY	2u
#define PWM_MSG_ENABLE	3u

extern ulmk_ep_t g_pwm_ep;
ulmk_tid_t pwm_spawn(uint8_t mod, uint8_t priority, size_t stack, uint64_t mask);

struct pwm_request {
	uint32_t channel;
	uint32_t hz;
	uint32_t duty;
	bool enable;
};

static inline struct pwm_request pwm_unpack_request(const ulmk_msg_t *msg)
{
	return (struct pwm_request){
		.channel = msg->words[0],
		.hz = msg->words[1],
		.duty = msg->label == PWM_MSG_CONFIG ? msg->words[2] : msg->words[1],
		.enable = msg->words[1] != 0u,
	};
}

static inline void pwm_pack_reply(ulmk_msg_t *reply, int rc)
{
	*reply = (ulmk_msg_t){ .words = { (uint32_t)rc } };
}

static inline int pwm_status(const ulmk_msg_t *reply)
{
	return (int32_t)reply->words[0];
}

static inline int pwm_call(uint32_t op, uint8_t channel, uint32_t arg,
			   uint32_t duty)
{
	ulmk_msg_t msg = { .label = op, .words = { channel, arg, duty } };
	int rc;

	if (g_pwm_ep == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	rc = ulmk_ep_call(g_pwm_ep, &msg);
	return rc == ULMK_OK ? pwm_status(&msg) : rc;
}

#endif
