/* SPDX-License-Identifier: MIT */
#include "_hardware.h"
#include "_protocol.h"

struct pwm_channel {
	uint16_t period;
	uint16_t active;
	bool enabled;
};

ulmk_ep_t g_pwm_ep __attribute__((section(".user_bss")));

static int configure(struct pwm_channel *ch, uint8_t n, uint32_t hz)
{
	uint32_t divisor = 1u;
	uint32_t ticks;
	int rc;

	if (!hz) {
		hz = pwm_caps.default_hz;
		if (!hz) {
			return ULMK_EINVAL;
		}
	}
	ticks = pwm_caps.clock_hz / hz;
	if (pwm_caps.prescaler) {
		if (ticks < 2u) {
			return ULMK_EINVAL;
		}
		/* Leave room for compare == period (continuous active output). */
		divisor = 1u + (ticks - 1u) / UINT16_MAX;
		ticks /= divisor;
	} else if (ticks < 2u) {
		ticks = 2u;
	} else if (ticks > UINT16_MAX) {
		ticks = UINT16_MAX;
	}
	rc = pwm_hw_configure(n, divisor - 1u, ticks);
	if (rc == ULMK_OK) {
		ch->period = ticks;
		ch->enabled = false;
	}
	return rc;
}

static int dispatch(struct pwm_channel *channels, const ulmk_msg_t *msg)
{
	struct pwm_request req = pwm_unpack_request(msg);
	uint32_t n = req.channel;
	struct pwm_channel *ch;
	int rc;

	if (n >= PWM_MAX_CH) {
		return ULMK_EINVAL;
	}
	ch = &channels[n];
	if (msg->label != PWM_MSG_CONFIG && !ch->period) {
		return ULMK_EINVAL;
	}
	if (msg->label == PWM_MSG_ENABLE) {
		ch->enabled = req.enable;
		pwm_hw_enable(n, ch->enabled, ch->enabled ? ch->active : 0u);
		return ULMK_OK;
	}
	if (msg->label != PWM_MSG_CONFIG && msg->label != PWM_MSG_DUTY) {
		return ULMK_EINVAL;
	}
	if (req.duty > 1000u) {
		if (!pwm_caps.clamp_duty) {
			return ULMK_EINVAL;
		}
		req.duty = 1000u;
	}
	if (msg->label == PWM_MSG_CONFIG) {
		rc = configure(ch, n, req.hz);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	ch->active = ch->period * req.duty / 1000u;
	if (ch->enabled) {
		pwm_hw_duty(n, ch->active);
	}
	return ULMK_OK;
}

static void pwm_server(void *arg)
{
	struct pwm_channel channels[PWM_MAX_CH] = {0};
	ulmk_ep_t ep = (uintptr_t)arg;
	ulmk_tid_t sender;
	ulmk_msg_t msg;
	bool ready = false;

	for (;;) {
		ulmk_msg_t reply;
		int rc;

		if (ulmk_ep_recv(ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		rc = ready ? dispatch(channels, &msg) : pwm_hw_init();
		ready = ready || rc == ULMK_OK;
		pwm_pack_reply(&reply, rc);
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

ulmk_tid_t pwm_spawn(uint8_t mod, uint8_t priority, size_t stack, uint64_t mask)
{
	ulmk_thread_attr_t attr = {
		.name = "pwm", .entry = pwm_server, .priority = priority,
		.stack_size = stack, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH, .resource_mask = mask,
	};
	ulmk_msg_t ready = {0};
	ulmk_tid_t tid;
	ulmk_ep_t ep;

	if (mod || g_pwm_ep != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	attr.arg = (void *)(uintptr_t)ep;
	tid = ulmk_thread_create(&attr);
	/* Only root knows the endpoint until the server confirms its maps. */
	if (tid != ULMK_TID_INVALID && (int32_t)tid != ULMK_EPERM) {
		if (ulmk_ep_call_timeout(ep, &ready, 100u) == ULMK_OK &&
		    pwm_status(&ready) == ULMK_OK) {
			g_pwm_ep = ep;
			return tid;
		}
		(void)ulmk_thread_kill(tid);
	}
	(void)ulmk_ep_destroy(ep);
	return ULMK_TID_INVALID;
}
