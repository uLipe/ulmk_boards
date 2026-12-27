/* SPDX-License-Identifier: MIT */
/*
 * tc275_lite/board_timer.c — thin wrapper over kernel sleep.
 *
 * STM0 CMP0/SR0 is owned by the arch tick.  TIM0 is mapped read-only for
 * board_timer_now_ticks() (silicon_stress / syscall_bench).
 */

#include <stdint.h>
#include <ulmk/microkernel.h>
#include "board_config.h"
#include "board_timer.h"

#define STM0_TIM0	(ULMK_DT_STM0_BASE + 0x010u)

void board_timer_sleep_us(uint32_t us)
{
	uint32_t ms = (us + 999u) / 1000u;

	if (ms == 0u)
		ms = 1u;
	(void)ulmk_sleep_ms(ms);
}

uint32_t board_timer_now_ticks(void)
{
	return *(volatile const uint32_t *)(uintptr_t)STM0_TIM0;
}

uint32_t board_timer_ticks_to_ns(uint32_t dt)
{
	uint64_t ns;

	ns = ((uint64_t)dt * 1000000000ull) / (uint64_t)ULMK_BOARD_FSTM_HZ;
	if (ns > 0xFFFFFFFFu)
		return 0xFFFFFFFFu;
	return (uint32_t)ns;
}

int board_timer_map_clock(void)
{
	void *stm = ulmk_mem_map((void *)(uintptr_t)ULMK_DT_STM0_BASE,
				 ULMK_DT_STM0_SIZE, ULMK_PERM_READ,
				 ULMK_MMAP_PERIPH);

	return stm ? ULMK_OK : ULMK_EPERM;
}

ulmk_tid_t board_timer_start(const ulmk_boot_info_t *info)
{
	int rc;

	(void)info;

	/* A failed userspace clock map must not disable scheduler sleeps. */
	rc = board_timer_map_clock();
	ulmk_tick_start();
	return rc == ULMK_OK ? ulmk_thread_self() : ULMK_TID_INVALID;
}
