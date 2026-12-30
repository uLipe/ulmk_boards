/* SPDX-License-Identifier: MIT */
#include "qspi_internal.h"

static uint32_t last_cr __attribute__((section(".user_bss")));

static int read_request(uint8_t n, uint32_t label, uint32_t value,
			uint8_t *data, size_t len, uint32_t *sr, uint32_t *cr)
{
	ulmk_msg_t msg;
	int ret;

	if (n >= QSPI_MAX || !data || !qspi_valid_request(label, value, len)) {
		return ULMK_EINVAL;
	}
	if (!g_qspi_ep) {
		return ULMK_ESRCH;
	}
	/*
	 * Same CUSTOM ioctl as the manager. Its public wrapper copies only
	 * five words; debug needs the sixth one for the CR snapshot.
	 */
	msg = qspi_request(label, value, len);
	ret = ulmk_ep_call(g_qspi_ep, &msg);
	if (ret != ULMK_OK) {
		return ret;
	}
	return qspi_result(&msg, data, len, sr, cr);
}

int qspi_cmd_read(uint8_t n, uint8_t cmd, uint8_t *data, size_t len)
{
	return read_request(n, QSPI_IOCTL_CMD_READ, cmd, data, len, NULL, NULL);
}

int qspi_cmd_read_dbg(uint8_t n, uint8_t cmd, uint8_t *data, size_t len,
		      uint32_t *sr_out)
{
	last_cr = 0u;
	if (sr_out) {
		*sr_out = 0u;
	}
	return read_request(n, QSPI_IOCTL_CMD_READ_DBG, cmd, data, len, sr_out, &last_cr);
}

uint32_t qspi_last_cr(void)
{
	return last_cr;
}

int qspi_read(uint8_t n, uint32_t addr, uint8_t *data, size_t len)
{
	return read_request(n, QSPI_IOCTL_READ, addr, data, len, NULL, NULL);
}
