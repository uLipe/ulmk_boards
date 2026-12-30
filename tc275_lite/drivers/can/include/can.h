/* SPDX-License-Identifier: MIT */
#ifndef CAN_H
#define CAN_H

#include <ulmk/microkernel.h>
#include <stdint.h>
#include "board_config.h"

#define CAN_MAX	ULMK_BOARD_CAN_MAX

typedef struct {
	uint32_t id;
	uint8_t  dlc;
	uint8_t  data[8];
} can_frame_t;

/*
 * @p n is the MultiCAN node / logical instance.
 * Pins + #NEN come from board_config; @p loopback enables internal LBM.
 */
ulmk_tid_t can_init(uint8_t n, uint32_t bitrate, int loopback);
/*
 * SEND waits up to 20 ms from TXRQ for TXPND, not for an RX frame. An
 * external bus needs a peer to ACK. Timeout does not cancel a frame: the
 * controller may retry it and subsequent sends fail while TXRQ remains set.
 * Requires a running kernel tick and a readable STM0 clock in the server.
 */
int can_send(uint8_t n, const can_frame_t *frame);
/* Blocking, serialized with SEND. The RX mailbox accepts standard ID 0x321. */
int can_recv(uint8_t n, can_frame_t *frame);
uint32_t can_last_diag(void);

#endif /* CAN_H */
