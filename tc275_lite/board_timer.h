/* SPDX-License-Identifier: MIT */
/*
 * Sleep uses the kernel tick. Reading the free-running clock requires
 * an STM0 mapping in the caller, independently of tick delivery.
 */

#ifndef BOARD_TIMER_H
#define BOARD_TIMER_H

#include <stdint.h>
#include <ulmk/microkernel.h>

/* Root only, once: arm the tick even if the local clock map fails.
 * The legacy entry returns the caller's TID on success, not a server.
 */
int board_timer_init(void);
ulmk_tid_t board_timer_start(const ulmk_boot_info_t *info);

/* Round up to whole ms (minimum 1), then to full kernel ticks.
 * Use the checked variant to observe cancellation or kernel errors.
 */
int board_timer_sleep_us_checked(uint32_t us);
void board_timer_sleep_us(uint32_t us);

/* board_timer_start maps the root. Explicitly delegated readers map once
 * in their own thread before calling board_timer_now_ticks().
 */
int board_timer_map_clock(void);
uint32_t board_timer_now_ticks(void);
uint32_t board_timer_ticks_to_ns(uint32_t dt);

#endif /* BOARD_TIMER_H */
