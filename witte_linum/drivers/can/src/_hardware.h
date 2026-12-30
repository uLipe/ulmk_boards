/* SPDX-License-Identifier: MIT */
#ifndef UL_CAN_HARDWARE_H
#define UL_CAN_HARDWARE_H

#include <can.h>

struct can_bus {
	uint8_t index;
	uint8_t irq;
	ulmk_notif_t irq_notif;
	bool loopback;
};

int can_hw_start(const struct can_bus *bus);
void can_hw_set_filter(const struct can_bus *bus, uint32_t id, uint32_t mask);
int can_hw_send(const struct can_bus *bus, const can_frame_t *frame);
int can_hw_recv(const struct can_bus *bus, can_frame_t *frame);

#endif
