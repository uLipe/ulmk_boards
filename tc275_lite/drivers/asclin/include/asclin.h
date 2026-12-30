/* SPDX-License-Identifier: MIT */
#ifndef ASCLIN_H
#define ASCLIN_H

#include <ulmk/microkernel.h>
#include <stdint.h>
#include <stddef.h>
#include "board_config.h"

#define ASCLIN_MAX	ULMK_BOARD_ASCLIN_MAX

/*
 * Optional pin override.  If NULL, board_config defaults for instance @p n
 * are used (alt function applied via pinmux — not by the app).
 */
typedef struct {
	uint8_t tx_port;
	uint8_t tx_pin;
	uint8_t rx_port;
	uint8_t rx_pin;
	uint8_t rx_alti;	/* ASCLIN IOCR.ALTI */
} asclin_pins_t;

/* Root only. Waits for ASCLIN0, its pads and the clock handshake.
 * The console uses 8N1 and a 16x oversampling clock derived from fa_hz. */
ulmk_tid_t asclin_init(uint8_t n, const asclin_pins_t *pins,
		       uint32_t baud, uint32_t fa_hz);

/* TX completion means FIFO acceptance, not the final stop bit on the wire. */
int asclin_tx_byte(uint8_t n, uint8_t byte);
int asclin_tx_buf(uint8_t n, const uint8_t *buf, size_t len);
/* Blocking RX serializes this instance until a byte arrives. The console
 * uses the nonblocking operation, which returns ULMK_ETIMEOUT if empty. */
int asclin_rx_byte(uint8_t n, uint8_t *out);
int asclin_rx_byte_nb(uint8_t n, uint8_t *out);
int asclin_set_baud(uint8_t n, uint32_t baud);

#endif /* ASCLIN_H */
