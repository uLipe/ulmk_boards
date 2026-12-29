/* SPDX-License-Identifier: MIT */
#ifndef UL_IPC_BYTES_H
#define UL_IPC_BYTES_H

#include <stddef.h>
#include <stdint.h>

/* The caller supplies a zeroed payload and checks the operation's byte limit. */
static inline void ipc_pack_bytes(uint32_t *words, const uint8_t *data,
				  size_t len)
{
	size_t i;

	for (i = 0u; i < len; i++) {
		words[i / 4u] |= (uint32_t)data[i] << ((i % 4u) * 8u);
	}
}

static inline void ipc_unpack_bytes(const uint32_t *words, uint8_t *data,
				    size_t len)
{
	size_t i;

	for (i = 0u; i < len; i++) {
		data[i] = (uint8_t)(words[i / 4u] >> ((i % 4u) * 8u));
	}
}

#endif /* UL_IPC_BYTES_H */
