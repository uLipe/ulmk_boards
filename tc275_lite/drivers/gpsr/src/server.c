/* SPDX-License-Identifier: MIT */
#include "_gpsr.h"
#include "_route.h"

struct gpsr_instance {
	ulmk_tid_t client;
	uint8_t index;
};

ulmk_ep_t gpsr_eps[GPSR_INSTANCES];
static struct gpsr_instance instances[GPSR_INSTANCES];

static int command(const ulmk_msg_t *msg, ulmk_notif_t irq, ulmk_notif_t *events)
{
	uint32_t ret;
	int rc;

	if (msg->label == GPSR_OPEN && *events == ULMK_NOTIF_INVALID &&
	    msg->words[0] != ULMK_NOTIF_INVALID && msg->words[0] != irq) {
		rc = ulmk_irq_bind_hw(ULMK_BOARD_IRQ_KICK_RX, irq, 0u,
				      ULMK_BOARD_IRQ_KICK_SRC);
		if (rc == ULMK_OK) {
			rc = ulmk_irq_enable(ULMK_BOARD_IRQ_KICK_RX);
		}
		if (rc == ULMK_OK) {
			*events = msg->words[0];
		}
		return rc;
	}
	if (*events == ULMK_NOTIF_INVALID) {
		return ULMK_EINVAL;
	}
	if (msg->label == GPSR_KICK) {
		ULMK_SYSCALL_0(ULMK_BOARD_IRQ_KICK_TIN, ret);
		return (int32_t)ret;
	}
	if (msg->label == GPSR_CLOSE) {
		rc = ulmk_irq_disable(ULMK_BOARD_IRQ_KICK_RX);
		if (rc == ULMK_OK) {
			*events = ULMK_NOTIF_INVALID;
		}
		return rc;
	}
	return ULMK_EINVAL;
}

static void gpsr_server(void *arg)
{
	const struct gpsr_instance *instance = arg;
	ulmk_tid_t client = instance->client;
	ulmk_ep_t ep = gpsr_eps[instance->index];
	ulmk_notif_t irq = ulmk_notif_create();
	ulmk_notif_t events = ULMK_NOTIF_INVALID;
	ulmk_tid_t sender;
	ulmk_msg_t msg;
	uint32_t bits;
	int rc;

	while (irq != ULMK_NOTIF_INVALID) {
		rc = ulmk_ep_recv_or_notif(ep, irq, GPSR_RX, &msg, &sender, &bits);
		if (rc != ULMK_OK && rc != 1) {
			break;
		}
		if (bits == GPSR_RX) {
			if (ulmk_irq_ack(ULMK_BOARD_IRQ_KICK_RX) != ULMK_OK ||
			    ulmk_notif_signal(events, GPSR_RX) != ULMK_OK) {
				break;
			}
			continue;
		}
		rc = sender == client ? command(&msg, irq, &events) : ULMK_EPERM;
		msg.words[0] = (uint32_t)rc;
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
	instances[index] = (struct gpsr_instance){ .index = index, .client = client };
	attr.arg = &instances[index];
	tid = ulmk_thread_create(&attr);
	if (tid == ULMK_TID_INVALID && ulmk_ep_destroy(gpsr_eps[index]) == ULMK_OK) {
		gpsr_eps[index] = ULMK_EP_INVALID;
	}
	return tid;
}
