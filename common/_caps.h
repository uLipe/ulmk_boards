/* SPDX-License-Identifier: MIT */
#ifndef UL_BOARD_CAPS_H
#define UL_BOARD_CAPS_H

#include <ulmk/microkernel.h>

static inline ulmk_msg_t adc_caps_reply(uint8_t channels, uint8_t bits,
				       uint16_t reference_mv)
{
	return (ulmk_msg_t){ .words = { ULMK_OK, channels, bits, reference_mv } };
}

static inline ulmk_msg_t uart_caps_reply(uint32_t min_baud, uint32_t max_baud,
					bool drain)
{
	return (ulmk_msg_t){ .words = { ULMK_OK, min_baud, max_baud, drain } };
}

#endif
