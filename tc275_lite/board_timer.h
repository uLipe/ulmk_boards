/* SPDX-License-Identifier: MIT */
/*
 * Sleep uses the kernel tick. Reading the free-running clock requires
 * an STM0 mapping in the caller, independently of tick delivery.
 */

#ifndef BOARD_TIMER_H
#define BOARD_TIMER_H

#include <ulmk/microkernel.h>
#include <stdint.h>

ulmk_tid_t board_timer_start(const ulmk_boot_info_t *info);
void board_timer_sleep_us(uint32_t us);

/* board_timer_start maps the root. Explicitly delegated readers map once
 * in their own thread before calling board_timer_now_ticks().
 */
int board_timer_map_clock(void);
uint32_t board_timer_now_ticks(void);
uint32_t board_timer_ticks_to_ns(uint32_t dt);

#endif /* BOARD_TIMER_H */
