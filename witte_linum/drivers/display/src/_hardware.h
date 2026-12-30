/* SPDX-License-Identifier: MIT */
#ifndef UL_DISPLAY_HARDWARE_H
#define UL_DISPLAY_HARDWARE_H

#include <stdint.h>
#include <ulmk/microkernel.h>

int display_hw_init(ulmk_notif_t vsync);
void display_hw_on(int on);
int display_hw_present(uint32_t addr);

#endif
