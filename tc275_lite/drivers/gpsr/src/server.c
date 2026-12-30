/* SPDX-License-Identifier: MIT */
#include "_gpsr.h"
#include <gpsr_route.h>

struct gpsr_instance {
	ulmk_tid_t client;
	ulmk_notif_t irq;
	ulmk_notif_t events;
	bool bound;
	bool closed;
	uint8_t index;
};

ulmk_ep_t gpsr_eps[GPSR_INSTANCES];
static struct gpsr_instance instances[GPSR_INSTANCES];

static int command(struct gpsr_instance *instance, const ulmk_msg_t *msg)
{
	ulmk_notif_t events = gpsr_events(msg);
	uint32_t ret;
	int rc;

	if (instance->events == ULMK_NOTIF_INVALID) {
		if (instance->closed || msg->label != GPSR_OPEN ||
		    events == ULMK_NOTIF_INVALID || events == instance->irq) {
			return ULMK_EINVAL;
		}
		if (!instance->bound) {
			rc = ulmk_irq_bind_hw(ULMK_BOARD_IRQ_KICK_RX, instance->irq, 0u,
					      ULMK_BOARD_IRQ_KICK_SRC);
			if (rc != ULMK_OK) {
				return rc;
			}
			instance->bound = true;
		}
		rc = ulmk_irq_enable(ULMK_BOARD_IRQ_KICK_RX);
		if (rc == ULMK_OK) {
			instance->events = events;
		}
		return rc;
	}
	if (msg->label == GPSR_KICK) {
		ULMK_SYSCALL_0(ULMK_BOARD_IRQ_KICK_TIN, ret);
		return (int32_t)ret;
	}
	if (msg->label == GPSR_CLOSE) {
		rc = ulmk_irq_disable(ULMK_BOARD_IRQ_KICK_RX);
		if (rc == ULMK_OK) {
			instance->events = ULMK_NOTIF_INVALID;
			instance->closed = true;
		}
		return rc;
	}
	return ULMK_EINVAL;
}

static void gpsr_server(void *arg)
{
	struct gpsr_instance *instance = arg;
	ulmk_tid_t client = instance->client;
	ulmk_ep_t ep = gpsr_eps[instance->index];
	ulmk_notif_t irq = instance->irq;
	ulmk_tid_t sender;
	ulmk_msg_t msg;
	uint32_t bits;
	int rc;

	for (;;) {
		rc = ulmk_ep_recv_or_notif(ep, irq, GPSR_RX, &msg, &sender, &bits);
		if (rc != ULMK_OK && rc != 1) {
			break;
		}
		if (bits == GPSR_RX) {
			if (instance->events == ULMK_NOTIF_INVALID) {
				continue;
			}
			if (ulmk_irq_ack(ULMK_BOARD_IRQ_KICK_RX) != ULMK_OK ||
			    ulmk_notif_signal(instance->events, GPSR_RX) != ULMK_OK) {
				break;
			}
			continue;
		}
		rc = sender == client ? command(instance, &msg) : ULMK_EPERM;
		gpsr_reply(&msg, rc);
		if (ulmk_ep_reply(sender, &msg) != ULMK_OK) {
			break;
		}
	}
	ulmk_thread_exit();
}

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
