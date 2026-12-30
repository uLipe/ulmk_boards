/* SPDX-License-Identifier: MIT */
#include "qspi_internal.h"
#include "_hardware.h"

#define QSPI_START	0u
#define QSPI_WAIT_MS	100u

ulmk_ep_t g_qspi_ep __attribute__((section(".user_bss")));
static ulmk_ep_t startup_ep __attribute__((section(".user_bss")));
static ulmk_tid_t server_tid __attribute__((section(".user_bss")));

static int qspi_dispatch(const ulmk_msg_t *msg, ulmk_msg_t *reply)
{
	struct qspi_status status = {0};
	struct qspi_request req;
	uint8_t data[QSPI_XFER_MAX];
	int ret;

	if (!g_qspi_ep) {
		return msg->label == QSPI_START ? qspi_hw_prepare() : ULMK_ESRCH;
	}
	if (!qspi_decode(msg, &req)) {
		return ULMK_EINVAL;
	}
	ret = qspi_hw_read(msg->label == QSPI_MSG_READ, req.value, data,
			   req.len, QSPI_WAIT_MS, &status);
	qspi_pack_data(reply, status.cr, status.sr, data, ret == ULMK_OK ? req.len : 0u);
	return ret;
}

static void qspi_server(void *arg)
{
	ulmk_ep_t ep = (ulmk_ep_t)arg;
	ulmk_msg_t msg;
	ulmk_tid_t sender;

	for (;;) {
		ulmk_msg_t reply = {0};

		if (ulmk_ep_recv(ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		qspi_set_status(&reply, qspi_dispatch(&msg, &reply));
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

ulmk_tid_t qspi_init(uint8_t n)
{
	ulmk_thread_attr_t attr = {
		.name = "qspi", .entry = qspi_server, .priority = 2u,
		.stack_size = 2048u, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
		.resource_mask = ULMK_BOARD_RESOURCE(QSPI),
	};
	ulmk_msg_t msg = { .label = QSPI_START };

	if (n >= QSPI_MAX || g_qspi_ep) {
		return ULMK_TID_INVALID;
	}
	if (!startup_ep) {
		startup_ep = ulmk_ep_create();
		if (!startup_ep) {
			return ULMK_TID_INVALID;
		}
	}
	if (!server_tid) {
		attr.arg = (void *)startup_ep;
		server_tid = ulmk_thread_create(&attr);
		if (!server_tid || server_tid == (ulmk_tid_t)(uint32_t)ULMK_EPERM) {
			server_tid = ULMK_TID_INVALID;
			if (ulmk_ep_destroy(startup_ep) == ULMK_OK) {
				startup_ep = ULMK_EP_INVALID;
			}
			return ULMK_TID_INVALID;
		}
	}
	if (ulmk_ep_call(startup_ep, &msg) != ULMK_OK ||
	    qspi_result(&msg, NULL, 0u, NULL, NULL) != ULMK_OK) {
		return ULMK_TID_INVALID;
	}
	g_qspi_ep = startup_ep;
	return server_tid;
}
