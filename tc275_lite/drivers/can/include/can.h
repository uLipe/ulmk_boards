/* SPDX-License-Identifier: MIT */
#ifndef CAN_H
#define CAN_H

#include <stdint.h>
#include <ulmk/can.h>
#include "board_config.h"

#define CAN_MAX	ULMK_BOARD_CAN_MAX

typedef ulmk_can_frame_t can_frame_t;

/*
 * @p n is the MultiCAN node / logical instance.
 * Pins + #NEN come from board_config; @p loopback enables internal LBM.
 */
ulmk_tid_t can_init(uint8_t n, uint32_t bitrate, int loopback);
/*
 * SEND waits once for TXPND with a 20 ms kernel timeout. An
 * external bus needs a peer to ACK. Timeout does not cancel a frame: the
 * controller may retry it and subsequent sends fail while TXRQ remains set.
 */
int can_send(uint8_t n, const can_frame_t *frame);
/* Blocking, serialized with SEND. Initially accepts all standard IDs. */
int can_recv(uint8_t n, can_frame_t *frame);
uint32_t can_last_diag(void);

#endif /* CAN_H */
