/* SPDX-License-Identifier: MIT */
/*
 * GPIO delegates PORT operations to pinmux over IPC. A single ERU owner
 * serializes subscription changes and interrupt delivery.
 */
#include <ulmk/microkernel.h>
#include <stdint.h>
#ifdef ULMK_USERSPACE_DRIVERS
#include <ulmk/driver.h>
#define GPIO_MSG_EDGES		5u
#endif
#include <pinmux.h>
#include "gpio_internal.h"
#include "board_config.h"

#define GPIO_STACK_SIZE		1536u
#define GPIO_MAX_SUBS		4u
#define GPIO_IRQ_BIT		0u
#define GPIO_SRPN		ULMK_BOARD_IRQ_GPIO_ERU
#define GPIO_SRC		ULMK_BOARD_SRC_SCU_ERU0

#include "_tc27d.h"

struct gpio_sub {
	const struct eru_pin *pin;
	ulmk_notif_t notif;
	uint8_t bit;
	uint8_t edge;
};

struct gpio_inst {
	struct gpio_sub subs[GPIO_MAX_SUBS];
	ulmk_ep_t ep;
	ulmk_notif_t irq_notif;
#ifdef ULMK_USERSPACE_DRIVERS
	ulmk_tid_t server;
#endif
};

ulmk_ep_t g_gpio_eps[GPIO_MAX] __attribute__((section(".user_bss")));
static struct gpio_inst g_gpio[GPIO_MAX] __attribute__((section(".user_bss")));

static int do_config(uint16_t enc, uint32_t dir, uint32_t pull)
{
	pinmux_cfg_t cfg;

	if (dir > GPIO_DIR_OUT || pull > GPIO_PULL_DOWN) {
		return ULMK_EINVAL;
	}
	cfg.port  = (uint8_t)(enc >> 8);
	cfg.pin   = (uint8_t)(enc & 0xFFu);
	cfg.dir   = (dir == GPIO_DIR_IN) ? PINMUX_DIR_IN : PINMUX_DIR_OUT;
	cfg.pull  = (uint8_t)pull;
	cfg.alt   = PINMUX_ALT_GPIO;
	cfg.flags = 0u;
	return pinmux_config(0u, &cfg);
}

static int do_subscribe(struct gpio_inst *inst, uint16_t enc, uint32_t edge,
			ulmk_notif_t n, uint32_t bit)
{
	const struct eru_pin *rp = eru_lookup(enc);
	struct gpio_sub *slot = NULL;
	bool armed = false;
	uint32_t i;

	if (!rp) {
#ifdef ULMK_USERSPACE_DRIVERS
		return ULMK_ENOTSUP;
#else
		return ULMK_EINVAL;
#endif
	}
	if (edge == GPIO_EVT_NONE || edge > GPIO_EVT_BOTH ||
	    bit > 31u || n == ULMK_NOTIF_INVALID) {
		return ULMK_EINVAL;
	}
	for (i = 0u; i < GPIO_MAX_SUBS; i++) {
		struct gpio_sub *sub = &inst->subs[i];

		if (!sub->pin) {
			slot = sub;
		} else if (sub->pin->ch == rp->ch) {
			/* EIFR identifies the channel, not the input or edge. */
			if (sub->pin != rp || sub->edge != edge) {
				return ULMK_EINVAL;
			}
			armed = true;
		}
	}
	if (!slot) {
		return ULMK_ENOMEM;
	}
	/* Validate the handle without setting a client bit. */
	if (ulmk_notif_signal(n, 0u) != ULMK_OK) {
		return ULMK_EINVAL;
	}
	*slot = (struct gpio_sub){ rp, n, (uint8_t)bit, (uint8_t)edge };
	if (!armed) {
		eru_arm(rp, edge);
	}
	return ULMK_OK;
}

static uint32_t take_events(const struct gpio_inst *inst)
{
	uint32_t mask = 0u;
	uint32_t i;

	for (i = 0u; i < GPIO_MAX_SUBS; i++) {
		const struct eru_pin *pin = inst->subs[i].pin;

		if (pin) {
			mask |= 1u << pin->ch;
		}
	}
	return eru_take(mask);
}

static int handle_irq(struct gpio_inst *inst)
{
	uint32_t events = take_events(inst);
	int rc = ulmk_irq_ack(GPIO_SRPN);
	uint32_t i;

	/* SRC.CLRR can discard a pulse while masked. Its EIFR bit persists. */
	events |= take_events(inst);
	for (i = 0u; i < GPIO_MAX_SUBS; i++) {
		struct gpio_sub *sub = &inst->subs[i];

		if (sub->pin && (events & (1u << sub->pin->ch)) &&
		    ulmk_notif_signal(sub->notif, 1u << sub->bit) != ULMK_OK) {
			sub->pin = NULL;
		}
	}
	return rc;
}

static int dispatch(struct gpio_inst *inst, const ulmk_msg_t *msg,
		    int irq_rc, int *value)
{
	struct gpio_request req;

	if (gpio_unpack(msg, &req) != ULMK_OK) {
		return ULMK_EINVAL;
	}
	switch (msg->label) {
	case GPIO_MSG_READY:
		return irq_rc;
	case GPIO_MSG_CONFIG:
		return do_config(req.pin, req.arg, req.extra);
	case GPIO_MSG_SET:
		return pinmux_set(req.pin, (int)req.arg);
	case GPIO_MSG_GET:
		return pinmux_get(req.pin, value);
#ifdef ULMK_USERSPACE_DRIVERS
	case GPIO_MSG_EDGES:
		*value = eru_lookup(req.pin) ? GPIO_EVT_BOTH : GPIO_EVT_NONE;
		return irq_rc;
#endif
	case GPIO_MSG_SUBSCRIBE:
		if (irq_rc != ULMK_OK) {
			return irq_rc;
		}
		return do_subscribe(inst, req.pin, req.arg, req.extra, req.bit);
	default:
		return ULMK_EINVAL;
	}
}

static void gpio_ipc_server(void *arg)
{
	struct gpio_inst *inst = arg;
	ulmk_msg_t msg;
	ulmk_tid_t sender;
	uint32_t bits;
	int irq_rc = start_eru();
	int rc;

	for (;;) {
		ulmk_msg_t reply;
		int value = 0;

		rc = ulmk_ep_recv_or_notif(inst->ep, inst->irq_notif, 1u << GPIO_IRQ_BIT,
					  &msg, &sender, &bits);
		if (bits) {
			if (irq_rc == ULMK_OK) {
				irq_rc = handle_irq(inst);
			}
			continue;
		}
		if (rc != ULMK_OK) {
			continue;
		}

		rc = dispatch(inst, &msg, irq_rc, &value);
		reply = gpio_reply(rc, value);
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

ulmk_tid_t gpio_init(uint8_t n)
{
	ulmk_thread_attr_t attr = {0};
	ulmk_msg_t ready = { .label = GPIO_MSG_READY };
	struct gpio_inst *inst;
	ulmk_tid_t ipc_tid;
	ulmk_ep_t ep;
	int ret;

	if (n >= GPIO_MAX || g_gpio_eps[n] != ULMK_EP_INVALID || !pinmux_started(0u)) {
		return ULMK_TID_INVALID;
	}
	inst = &g_gpio[n];
	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	inst->ep = ep;
	/* A bind cannot be detached. Reuse it if thread creation failed. */
	if (inst->irq_notif == ULMK_NOTIF_INVALID) {
		inst->irq_notif = ulmk_notif_create();
		if (inst->irq_notif == ULMK_NOTIF_INVALID) {
			ulmk_ep_destroy(ep);
			return ULMK_TID_INVALID;
		}
		ret = ulmk_irq_bind_hw(GPIO_SRPN, inst->irq_notif, GPIO_IRQ_BIT,
				       (uintptr_t)GPIO_SRC);
		if (ret != ULMK_OK) {
			ulmk_notif_destroy(inst->irq_notif);
			inst->irq_notif = ULMK_NOTIF_INVALID;
			ulmk_ep_destroy(ep);
			return ULMK_TID_INVALID;
		}
	}

	attr.name       = "gpio_ipc";
	attr.entry      = gpio_ipc_server;
	attr.arg        = inst;
	attr.priority   = 2u;
	attr.stack_size = GPIO_STACK_SIZE;
	attr.privilege  = ULMK_PRIV_DRIVER;
	attr.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ;
	attr.resource_mask = ULMK_BOARD_RESOURCE(SCU_ERU);
	ipc_tid = ulmk_thread_create(&attr);
	if (ipc_tid != ULMK_TID_INVALID && ipc_tid != (ulmk_tid_t)ULMK_EPERM) {
		if (ulmk_ep_call(ep, &ready) == ULMK_OK &&
		    gpio_status(&ready, NULL) == ULMK_OK) {
#ifdef ULMK_USERSPACE_DRIVERS
			inst->server = ipc_tid;
#endif
			g_gpio_eps[n] = ep;
			return ipc_tid;
		}
		(void)ulmk_irq_disable(GPIO_SRPN);
		(void)ulmk_thread_kill(ipc_tid);
	}
	(void)ulmk_ep_destroy(ep);
	return ULMK_TID_INVALID;
}

#ifdef ULMK_USERSPACE_DRIVERS
int ulmk_start_gpio(const struct ulmk_device_desc *desc, const ulmk_boot_info_t *info,
		    struct ulmk_device_binding *out)
{
	uint8_t n = desc->instance;

	(void)info;
	if (n >= GPIO_MAX) {
		return ULMK_EINVAL;
	}
	if (g_gpio_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	out->ep = g_gpio_eps[n];
	out->server = g_gpio[n].server;
	return ULMK_OK;
}
#endif
