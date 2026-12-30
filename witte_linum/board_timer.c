/* SPDX-License-Identifier: MIT */
/*
 * Board timer — SysTick wheel via ulmk_sleep_ms; free-running TIM2 for
 * board_timer_now_ticks() (userspace-mapped; DWT is privileged-only).
 */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include "board_ll.h"
#include "board_timer.h"
#include "board_config.h"

#define BOARD_TIM	((TIM_TypeDef *)(uintptr_t)ULMK_BOARD_HIL_TIMER_BASE)

/* Preserves zero before start; the reader still needs its own MPU mapping. */
static bool clock_running __attribute__((section(".user_bss")));

uint32_t board_timer_now_ticks(void)
{
	return clock_running ? LL_TIM_GetCounter(BOARD_TIM) : 0u;
}

uint32_t board_timer_now_ms(void)
{
	return board_timer_now_ticks() / (ULMK_BOARD_FSTM_HZ / 1000u);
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

static int map_timer(uint32_t perms)
{
	void *map;

	map = ulmk_mem_map(BOARD_TIM, ULMK_BOARD_HIL_TIMER_SIZE, perms,
			   ULMK_MMAP_PERIPH);
	return map == BOARD_TIM ? ULMK_OK : ULMK_EPERM;
}

int board_timer_map_clock(void)
{
	return map_timer(ULMK_PERM_READ);
}

int board_timer_init(void)
{
	int rc;

	rc = map_timer(ULMK_PERM_READ | ULMK_PERM_WRITE);
	if (rc == ULMK_OK) {
		/* Reset all CR1 modes before loading PSC/ARR, not just CEN. */
		WRITE_REG(BOARD_TIM->CR1, 0u);
		LL_TIM_SetPrescaler(BOARD_TIM, 0u);
		LL_TIM_SetAutoReload(BOARD_TIM, UINT32_MAX);
		LL_TIM_GenerateEvent_UPDATE(BOARD_TIM);
		LL_TIM_EnableCounter(BOARD_TIM);
		if (!LL_TIM_IsEnabledCounter(BOARD_TIM)) {
			rc = ULMK_EINVAL;
		}
	}
	clock_running = rc == ULMK_OK;
	/* SysTick is independent of the optional TIM2 counter. */
	ulmk_tick_start();
	return rc;
}

ulmk_tid_t board_timer_start(const ulmk_boot_info_t *info)
{
	(void)info;
	return board_timer_init() == ULMK_OK ? ulmk_thread_self() : ULMK_TID_INVALID;
}
