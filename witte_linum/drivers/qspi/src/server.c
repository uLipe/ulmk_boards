/* SPDX-License-Identifier: MIT */
#include <ulmk/driver.h>
#include "qspi_internal.h"
#include "_hardware.h"

#define QSPI_WAIT_MS	100u

ulmk_ep_t g_qspi_ep __attribute__((section(".user_bss")));
static ulmk_ep_t startup_ep __attribute__((section(".user_bss")));
static ulmk_tid_t server_tid __attribute__((section(".user_bss")));

static int open_flash(void *ctx)
{
	(void)ctx;
	/* Root's first OPEN prepares the instance before publishing its endpoint. */
	return g_qspi_ep ? ULMK_OK : qspi_hw_prepare();
}

static int close_flash(void *ctx)
{
	(void)ctx;
	return ULMK_OK;
}

/* doc:start custom */
static int read_flash(void *ctx, uint32_t req, uint32_t *args, uint32_t count)
{
	struct qspi_status status = { 0 };
	uint8_t data[QSPI_XFER_MAX];
	uint32_t value;
	uint32_t len;
	int rc;

	(void)ctx;
	if (!g_qspi_ep) {
		return ULMK_ESRCH;
	}
	rc = qspi_decode(req, args, count, &value, &len);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = qspi_hw_read(req == QSPI_IOCTL_READ, value, data, len, QSPI_WAIT_MS, &status);
	qspi_pack_reply(args, req, rc, data, len, status.sr, status.cr);
	return rc;
}

static void qspi_server(void *arg)
{
	static const struct ulmk_dev_ops ops = {
		.open = open_flash,
		.close = close_flash,
		.ioctl = read_flash,
	};

	ulmk_dev_serve((ulmk_ep_t)arg, &ops, NULL);
}
/* doc:end custom */

static int start_flash(uint8_t n)
{
	ulmk_thread_attr_t attr = {
		.name = "qspi", .entry = qspi_server, .priority = 2u,
		.stack_size = 2048u, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ,
		.resource_mask = ULMK_BOARD_RESOURCE(QSPI),
	};
	ulmk_msg_t msg = { .label = ULMK_DEV_REQ_OPEN };
	int rc;

	if (n >= QSPI_MAX || g_qspi_ep) {
		return ULMK_EINVAL;
	}
	if (!startup_ep) {
		startup_ep = ulmk_ep_create();
		if (!startup_ep) {
			return ULMK_ENOMEM;
		}
	}
	if (!server_tid) {
		attr.arg = (void *)startup_ep;
		server_tid = ulmk_thread_create(&attr);
		if (!server_tid || server_tid == (ulmk_tid_t)(uint32_t)ULMK_EPERM) {
			rc = server_tid ? ULMK_EPERM : ULMK_ENOMEM;
			server_tid = ULMK_TID_INVALID;
			if (ulmk_ep_destroy(startup_ep) == ULMK_OK) {
				startup_ep = ULMK_EP_INVALID;
			}
			return rc;
		}
	}
	rc = ulmk_ep_call(startup_ep, &msg);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = qspi_status(&msg);
	if (rc == ULMK_OK) {
		g_qspi_ep = startup_ep;
	}
	return rc;
}

ulmk_tid_t qspi_init(uint8_t n)
{
	return start_flash(n) == ULMK_OK ? server_tid : ULMK_TID_INVALID;
}

int ulmk_start_qspi(const struct ulmk_device_desc *desc,
		    const ulmk_boot_info_t *info, struct ulmk_device_binding *out)
{
	int rc;

	(void)info;
	if (!(desc->flags & ULMK_DEVICE_CUSTOM) || desc->class != ULMK_DEV_CLASS_NONE) {
		return ULMK_EINVAL;
	}
	rc = start_flash(desc->instance);
	if (rc == ULMK_OK) {
		out->server = server_tid;
		out->ep = g_qspi_ep;
	}
	return rc;
}
