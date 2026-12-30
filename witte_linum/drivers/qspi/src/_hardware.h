/* SPDX-License-Identifier: MIT */
#ifndef UL_QSPI_HARDWARE_H
#define UL_QSPI_HARDWARE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct qspi_status {
	uint32_t sr;
	uint32_t cr;
};

int qspi_hw_prepare(void);
int qspi_hw_read(bool addressed, uint32_t value, uint8_t *data, size_t len,
		 uint32_t timeout_ms, struct qspi_status *status);

#endif
