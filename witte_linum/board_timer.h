/* SPDX-License-Identifier: MIT */
#ifndef BOARD_TIMER_H
#define BOARD_TIMER_H

#include <stdint.h>
#include <ulmk/microkernel.h>

/* Root only, once: start SysTick even on a TIM2 error.
 * The legacy entry returns the caller's TID on success, not a server.
 */
int board_timer_init(void);
ulmk_tid_t board_timer_start(const ulmk_boot_info_t *info);

/* Round up to whole ms (minimum 1), then to full kernel ticks.
 * Use the checked variant to observe cancellation or kernel errors.
 */
int board_timer_sleep_us_checked(uint32_t us);
void board_timer_sleep_us(uint32_t us);

/* After successful init, readers without an inherited map must map TIM2
 * read-only in their own context. Both readings wrap with the 32-bit CNT
 * (~17.90 s at 240 MHz); subtract raw ticks before converting deltas.
 */
int board_timer_map_clock(void);
uint32_t board_timer_now_ticks(void);
uint32_t board_timer_now_ms(void);
uint32_t board_timer_ticks_to_ns(uint32_t dt);

#endif /* BOARD_TIMER_H */
