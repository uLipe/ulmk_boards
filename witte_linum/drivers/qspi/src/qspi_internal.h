/* SPDX-License-Identifier: MIT */
#ifndef QSPI_INTERNAL_H
#define QSPI_INTERNAL_H

#include <qspi.h>
#include "drivers/_ipc_bytes.h"

extern ulmk_ep_t g_qspi_ep;

_Static_assert(ULMK_MSG_WORDS == 6u && QSPI_XFER_MAX == 4u * sizeof(uint32_t),
	       "QSPI debug ioctl requires status, data and CR");

static inline bool qspi_valid_request(uint32_t req, uint32_t value, size_t len)
{
	if (!len || len > QSPI_XFER_MAX) {
		return false;
	}
	if (req == QSPI_IOCTL_CMD_READ || req == QSPI_IOCTL_CMD_READ_DBG) {
		return value <= UINT8_MAX;
	}
	return req == QSPI_IOCTL_READ && value <= ULMK_BOARD_QSPI_FLASH_SIZE - len;
}

static inline ulmk_msg_t qspi_request(uint32_t req, uint32_t value, size_t len)
{
	return (ulmk_msg_t){ .label = req, .words = { value, len } };
}

static inline int qspi_decode(uint32_t req, const uint32_t *args, uint32_t count,
			      uint32_t *value, uint32_t *len)
{
	if (count < ULMK_MSG_WORDS) {
		return ULMK_EINVAL;
	}
	switch (req) {
	case QSPI_IOCTL_JEDEC:
		*value = 0x9fu;
		*len = 3u;
		return ULMK_OK;
	case QSPI_IOCTL_READ:
	case QSPI_IOCTL_CMD_READ:
	case QSPI_IOCTL_CMD_READ_DBG:
		*value = args[0];
		*len = args[1];
		return qspi_valid_request(req, *value, *len) ? ULMK_OK : ULMK_EINVAL;
	default:
		return ULMK_ENOTSUP;
	}
}

static inline int qspi_status(const ulmk_msg_t *msg)
{
	return (int32_t)msg->words[0];
}

/*
 * Preserve the four-word JEDEC ABI. Debug reads use all six ioctl words
 * so a full FIFO and both register snapshots travel in the same reply.
 */
static inline void qspi_pack_reply(uint32_t *args, uint32_t req, int rc,
				   const uint8_t *data, size_t len, uint32_t sr, uint32_t cr)
{
	size_t i;

	args[0] = (uint32_t)rc;
	for (i = 1u; i < ULMK_MSG_WORDS; i++) {
		args[i] = 0u;
	}
	if (rc == ULMK_OK) {
		ipc_pack_bytes(args + 1, data, len);
	}
	if (req == QSPI_IOCTL_JEDEC) {
		args[2] = sr;
		args[3] = cr;
	} else if (req == QSPI_IOCTL_CMD_READ_DBG) {
		args[rc == ULMK_OK ? 0 : 1] = sr;
		args[5] = cr;
	}
}

static inline int qspi_result(const ulmk_msg_t *msg, uint8_t *data, size_t len,
			      uint32_t *sr, uint32_t *cr)
{
	int rc = qspi_status(msg);

	if (sr) {
		*sr = rc < 0 ? msg->words[1] : msg->words[0];
	}
	if (cr) {
		*cr = msg->words[5];
	}
	if (rc < 0) {
		return rc;
	}
	ipc_unpack_bytes(&msg->words[1], data, len);
	return ULMK_OK;
}

#endif
