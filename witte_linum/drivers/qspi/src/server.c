/* SPDX-License-Identifier: MIT */
#include "qspi_internal.h"
#include "_hardware.h"

#define QSPI_START	0u
#define QSPI_WAIT_MS	100u

ulmk_ep_t g_qspi_ep __attribute__((section(".user_bss")));
static ulmk_ep_t startup_ep __attribute__((section(".user_bss")));
static ulmk_tid_t server_tid __attribute__((section(".user_bss")));

#ifdef ULMK_USERSPACE_DRIVERS
#include <ulmk/driver.h>

static bool custom __attribute__((section(".user_bss")));

static int session(void *ctx)
{
	(void)ctx;
	return ULMK_OK;
}

static int read_jedec(void *ctx, uint32_t req, uint32_t *args, uint32_t count)
{
	struct qspi_status status = { 0 };
	uint8_t id[3];
	int rc;

	(void)ctx;
	if (req != QSPI_IOCTL_JEDEC) {
		return ULMK_ENOTSUP;
	}
	if (count < 4u) {
		return ULMK_EINVAL;
	}
	rc = qspi_hw_read(false, 0x9fu, id, sizeof(id), QSPI_WAIT_MS, &status);
	args[0] = (uint32_t)rc;
	args[1] = rc == ULMK_OK ? id[0] | (id[1] << 8) | ((uint32_t)id[2] << 16) : 0u;
	args[2] = status.sr;
	args[3] = status.cr;
	return rc;
}

static const struct ulmk_dev_ops qspi_ops = {
	.open = session,
	.close = session,
	.ioctl = read_jedec,
};

int ulmk_start_qspi(const struct ulmk_device_desc *desc,
		    const ulmk_boot_info_t *info, struct ulmk_device_binding *out)
{
	(void)info;
	custom = true;
	out->server = qspi_init(desc->instance);
	out->ep = g_qspi_ep;
	return out->server == ULMK_TID_INVALID ? ULMK_ENOMEM : ULMK_OK;
}
#endif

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
		int rc;

		if (ulmk_ep_recv(ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		rc = qspi_dispatch(&msg, &reply);
		qspi_set_status(&reply, rc);
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
#ifdef ULMK_USERSPACE_DRIVERS
		if (custom && msg.label == QSPI_START && rc == ULMK_OK) {
			ulmk_dev_serve(ep, &qspi_ops, NULL);
		}
#endif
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
