/* SPDX-License-Identifier: MIT */
#ifndef BOARD_START_COMMON_H
#define BOARD_START_COMMON_H

#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <sys/mman.h>
#include <ulmk/microkernel.h>
#include "board_config.h"

/* Keep the real vendor SFRs, with anonymous pages instead of a bus. */
static void map_io(uintptr_t base, size_t size)
{
	void *p = mmap((void *)base, size, PROT_READ | PROT_WRITE,
		       MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

	assert(p == (void *)base);
}

static unsigned int ticks_started;
static uint32_t sleep_total;
static uint32_t permissions;
static bool map_fail;
static bool cancel;

static void *test_map(void *base, size_t size, uint32_t perms, uint32_t flags)
{
	assert((uintptr_t)base == CLOCK_BASE && size == CLOCK_SIZE);
	assert(flags == ULMK_MMAP_PERIPH);
	permissions = perms;
	return map_fail ? NULL : base;
}

static int test_sleep(uint32_t ms)
{
	assert(ms > 0u && ms <= 60000u);
	sleep_total += ms;
	return cancel ? ULMK_ECANCELED : ULMK_OK;
}

#define UL_BOARD_H
#define ulmk_tick_start()	((void)ticks_started++)
#define ulmk_mem_map		test_map
#define ulmk_thread_self()	((ulmk_tid_t)42u)
#define ulmk_sleep_ms		test_sleep
#include "board_timer.c"

static void test_timer(uint32_t init_permissions)
{
	map_fail = true;
	assert(board_timer_start(NULL) == ULMK_TID_INVALID);
	assert(ticks_started == 1u);
	map_fail = false;
	assert(board_timer_start(NULL) == 42u);
	assert(ticks_started == 2u && permissions == init_permissions);
	assert(board_timer_map_clock() == ULMK_OK);
	assert(permissions == ULMK_PERM_READ && ticks_started == 2u);
	assert(board_timer_ticks_to_ns(ULMK_BOARD_FSTM_HZ) == 1000000000u);
	assert(board_timer_ticks_to_ns(UINT32_MAX) == UINT32_MAX);

	board_timer_sleep_us(0u);
	board_timer_sleep_us(1000u);
	board_timer_sleep_us(1001u);
	assert(sleep_total == 4u);
	sleep_total = 0u;
	assert(board_timer_sleep_us_checked(UINT32_MAX) == ULMK_OK);
	assert(sleep_total == 4294968u);
	sleep_total = 0u;
	cancel = true;
	assert(board_timer_sleep_us_checked(UINT32_MAX) == ULMK_ECANCELED);
	assert(sleep_total == 60000u);
}

#endif
