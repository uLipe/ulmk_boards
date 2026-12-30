/* SPDX-License-Identifier: MIT */
#define CLOCK_BASE	ULMK_DT_TIM2_BASE
#define CLOCK_SIZE	ULMK_DT_TIM2_SIZE
#include "common.h"

static jmp_buf stopped;
static unsigned int failure;
static unsigned int vos;
static bool pll3_locked;

/* Model asynchronous clock acknowledgements, not the configuration writes. */
#undef __DSB
#undef __WFI
#define __DSB()		((void)0)
#define __WFI()		longjmp(stopped, 1)
#define LL_APB4_GRP1_IsEnabledClock(mask)	(failure != CLOCK_SYSCFG)
#define LL_PWR_IsActiveFlag_ACTVOS()		(failure != CLOCK_SUPPLY)
#define LL_PWR_IsActiveFlag_VOS()		(failure != vos && (++vos, 1))
#define LL_FLASH_GetLatency()	(failure == CLOCK_FLASH ? 0u : LL_FLASH_LATENCY_4)
#define LL_RCC_HSE_IsReady()			(failure != CLOCK_HSE)
#define LL_RCC_PLL1_IsReady()			(failure != CLOCK_PLL1)
#define LL_RCC_PLL3_IsReady()			(pll3_locked && (RCC->CR & RCC_CR_PLL3ON))
#define LL_RCC_GetSysClkSource() \
	(failure == CLOCK_SWITCH ? 0u : LL_RCC_SYS_CLKSOURCE_STATUS_PLL1)
#include "board_init.c"

static unsigned int cache_calls;
static unsigned int cache_error;
static bool bad_data;

static int test_cache(const void *base, size_t size)
{
	assert((uintptr_t)base == ULMK_BOARD_SDRAM_BASE && size == 8u);
	cache_calls++;
	if (bad_data && cache_calls == 1u) {
		*(volatile uint32_t *)base = 0u;
	}
	return cache_calls == cache_error ? ULMK_EPERM : ULMK_OK;
}

#define ulmk_dcache_clean_invalidate	test_cache
#include "board_sdram.c"

static void test_boot(void)
{
	volatile uint32_t *mark = (volatile uint32_t *)ULMK_DT_SDRAM_MARK_BASE;
	volatile uint32_t *ram = (volatile uint32_t *)ULMK_BOARD_SDRAM_BASE;

	for (failure = CLOCK_SYSCFG; failure <= CLOCK_SWITCH; failure++) {
		mark[0] = SDRAM_MARK_OK;
		vos = CLOCK_VOS1;
		if (!setjmp(stopped)) {
			ulmk_board_init();
			assert(0);
		}
		assert(mark[1] == failure && !ulmk_board_ready_resources());
		assert(!FMC_Bank1_R->BTCR[0]);
	}
	failure = CLOCK_OK;
	assert(!fmc_sdram_init());
	ram[0] = 42u;
	FMC_Bank5_6_R->SDSR = FMC_SDSR_MODES1;
	ulmk_board_init();
	assert(!ulmk_board_ready_resources() && ram[0] == 42u);
	assert((FMC_Bank5_6_R->SDCMR & FMC_SDCMR_MODE) == SDRAM_CMD_CLK_ENABLE);
	FMC_Bank5_6_R->SDSR = FMC_SDSR_RE;
	ulmk_board_init();
	assert(!ulmk_board_ready_resources() && ram[0] == 42u);
	FMC_Bank5_6_R->SDSR = 0u;
	ulmk_board_init();
	assert(mark[1] == CLOCK_OK && mark[0] == SDRAM_MARK_OK);
	assert(ulmk_board_ready_resources() == (UINT64_C(1) << ULMK_RESOURCE_ID_SDRAM));
	assert(LL_AHB4_GRP1_IsEnabledClock(LL_AHB4_GRP1_PERIPH_GPIOA));
	assert(!(RCC->CR & RCC_CR_PLL3ON));
	pll3_locked = true;
	ulmk_board_init();
	assert(ulmk_board_ready_resources() ==
	       (ULMK_BOARD_RESOURCE(SDRAM) | ULMK_BOARD_RESOURCE(LTDC)));
	pll3_locked = false;
	ulmk_board_init();
	assert(ulmk_board_ready_resources() == ULMK_BOARD_RESOURCE(SDRAM));
	assert(FMC_Bank5_6_R->SDRTR == 1855u << FMC_SDRTR_COUNT_Pos);
	assert(ram[0] == SDRAM_MAGIC_A && ram[1] == SDRAM_MAGIC_B);
}

static void test_sdram(void)
{
	volatile uint32_t *ram = (volatile uint32_t *)ULMK_BOARD_SDRAM_BASE;

	ram[0] = 42u;
	ram[1] = 13u;
	for (cache_error = 0u; cache_error <= 2u; cache_error++) {
		cache_calls = 0u;
		assert(board_sdram_probe() == (cache_error ? ULMK_EPERM : ULMK_OK));
		assert(cache_calls == 2u && ram[0] == 42u && ram[1] == 13u);
	}
	cache_calls = 0u;
	bad_data = true;
	assert(!board_sdram_ready());
	assert(ram[0] == 42u && ram[1] == 13u);
}

int main(void)
{
	map_io(ULMK_DT_PERIPH_BASE, ULMK_DT_PERIPH_SIZE);
	map_io(ULMK_DT_SDRAM_MARK_BASE & ~0xfffu, 4096u);
	map_io(ULMK_BOARD_SDRAM_BASE, 4096u);
	test_boot();
	test_sdram();
	assert(!board_timer_now_ticks());
	test_timer(ULMK_PERM_READ | ULMK_PERM_WRITE);
	assert(TIM2->CR1 == TIM_CR1_CEN && !TIM2->PSC && TIM2->ARR == UINT32_MAX);
	TIM2->CNT = 240000u;
	assert(board_timer_now_ticks() == 240000u && board_timer_now_ms() == 1u);
	puts("Linum clock failures, SDRAM, cache and timer: PASS");
	return 0;
}
