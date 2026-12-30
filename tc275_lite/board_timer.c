/* SPDX-License-Identifier: MIT */
/*
 * tc275_lite/board_timer.c — thin wrapper over kernel sleep.
 *
 * STM0 CMP0/SR0 is owned by the arch tick.  TIM0 is mapped read-only for
 * board_timer_now_ticks() (silicon_stress / syscall_bench).
 */

#include <stdint.h>
#include <ulmk/microkernel.h>
#include "Ifx_Cfg.h"
#include "Stm/Std/IfxStm.h"
#include "board_config.h"
#include "board_timer.h"

int board_timer_sleep_us_checked(uint32_t us)
{
	uint32_t ms = us ? 1u + (us - 1u) / 1000u : 1u;
	int rc;

	/* One minute fits the timing wheel at the board's 1 kHz tick. */
	while (ms > 60000u) {
		rc = ulmk_sleep_ms(60000u);
		if (rc != ULMK_OK) {
			return rc;
		}
		ms -= 60000u;
	}
	return ulmk_sleep_ms(ms);
}

void board_timer_sleep_us(uint32_t us)
{
	(void)board_timer_sleep_us_checked(us);
}

uint32_t board_timer_now_ticks(void)
{
	return IfxStm_getLower((Ifx_STM *)(uintptr_t)ULMK_DT_STM0_BASE);
}

uint32_t board_timer_ticks_to_ns(uint32_t dt)
{
	uint64_t ns;

	ns = ((uint64_t)dt * 1000000000ull) / (uint64_t)ULMK_BOARD_FSTM_HZ;
	if (ns > UINT32_MAX) {
		return UINT32_MAX;
	}
	return (uint32_t)ns;
}

int board_timer_map_clock(void)
{
	void *stm = ulmk_mem_map((void *)(uintptr_t)ULMK_DT_STM0_BASE,
				 ULMK_DT_STM0_SIZE, ULMK_PERM_READ,
				 ULMK_MMAP_PERIPH);

	return (uintptr_t)stm == ULMK_DT_STM0_BASE ? ULMK_OK : ULMK_EPERM;
}

int board_timer_init(void)
{
	int rc;

	/* A failed userspace clock map must not disable scheduler sleeps. */
	rc = board_timer_map_clock();
	ulmk_tick_start();
	return rc;
}

ulmk_tid_t board_timer_start(const ulmk_boot_info_t *info)
{
	(void)info;
	return board_timer_init() == ULMK_OK ? ulmk_thread_self() : ULMK_TID_INVALID;
}
