/* SPDX-License-Identifier: MIT */
#ifndef QSPI_INTERNAL_H
#define QSPI_INTERNAL_H

#include <ulmk/microkernel.h>
#include <qspi.h>
#include "drivers/_ipc_bytes.h"

#define QSPI_MSG_CMD_READ	1u
#define QSPI_MSG_READ		2u
#define QSPI_XFER_MAX		16u

/* Reply: label = CR, word 0 = status, word 1 = SR, words 2..5 = data. */
_Static_assert(QSPI_XFER_MAX <= (ULMK_MSG_WORDS - 2u) * sizeof(uint32_t),
	       "QSPI data overlaps diagnostics");

static inline bool qspi_valid_request(uint32_t label, uint32_t value, size_t len)
{
	if (!len || len > QSPI_XFER_MAX) {
		return false;
	}
	if (label == QSPI_MSG_CMD_READ) {
		return value <= UINT8_MAX;
	}
	return label == QSPI_MSG_READ && value <= ULMK_BOARD_QSPI_FLASH_SIZE - len;
}

extern ulmk_ep_t g_qspi_ep;

struct qspi_request {
	uint32_t value;
	uint32_t len;
};

static inline ulmk_msg_t qspi_request(uint32_t label, uint32_t value, uint32_t len)
{
	return (ulmk_msg_t){ .label = label, .words = { value, len } };
}

static inline bool qspi_decode(const ulmk_msg_t *msg, struct qspi_request *req)
{
	req->value = msg->words[0];
	req->len = msg->words[1];
	return qspi_valid_request(msg->label, req->value, req->len);
}

static inline void qspi_pack_data(ulmk_msg_t *msg, uint32_t cr, uint32_t sr,
				  const uint8_t *data, size_t len)
{
	msg->label = cr;
	msg->words[1] = sr;
	if (len) {
		ipc_pack_bytes(&msg->words[2], data, len);
	}
}

static inline void qspi_set_status(ulmk_msg_t *msg, int rc)
{
	msg->words[0] = (uint32_t)rc;
}

static inline int qspi_result(const ulmk_msg_t *msg, uint8_t *data, size_t len,
			      uint32_t *sr, uint32_t *cr)
{
	int rc = (int32_t)msg->words[0];

	if (sr) {
		*sr = msg->words[1];
	}
	if (cr) {
		*cr = msg->label;
	}
	if (rc == ULMK_OK && len) {
		ipc_unpack_bytes(&msg->words[2], data, len);
	}
	return rc;
}

#endif /* QSPI_INTERNAL_H */
