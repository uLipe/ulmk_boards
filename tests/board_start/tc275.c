/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include "IfxCpu_reg.h"
#include "IfxStm_reg.h"

/* The actual iLLD compiler intrinsics are only available on TriCore. */
typedef uint32_t uint32;
#define IFXCPU_H
#define IFXSCUWDT_H
#define IFXSTM_H
#define IfxStm_getLower(stm)	((stm)->TIM0.U)
#define IfxCpu_getCoreIndex()	2u
#define IfxScuWdt_getCpuWatchdogPasswordInline(wdt)	0x1234u
#define IfxScuWdt_getSafetyWatchdogPasswordInline()	0x2468u
#define __dsync()		((void)0)
#define CLOCK_BASE		ULMK_DT_STM0_BASE
#define CLOCK_SIZE		ULMK_DT_STM0_SIZE
#include "common.h"
#include "board_init.c"
#include "board_cpu.c"

static jmp_buf root_exit;
#define ulmk_thread_exit()	longjmp(root_exit, 1)
#include "board_services.c"

static uint32_t mark;
static ulmk_tid_t pinmux_tid = 5u;
static ulmk_tid_t console_tid = 6u;
static ulmk_tid_t gpio_tid = 7u;
static int led_rc;
static unsigned int messages;

void ulmk_board_hil_mark(uint32_t stage)
{
	mark = stage;
}

ulmk_tid_t pinmux_init(uint8_t n)
{
	assert(n == 0u && mark == 1u);
	return pinmux_tid;
}

ulmk_tid_t board_console_start(const ulmk_boot_info_t *info)
{
	assert(info && pinmux_tid == 5u);
	return console_tid;
}

void board_console_puts(const char *message)
{
	assert(console_tid == 6u && message);
	messages++;
}

ulmk_tid_t gpio_init(uint8_t n)
{
	assert(n == 0u && mark == 3u && !map_fail);
	return gpio_tid;
}

int board_leds_init(void)
{
	assert(gpio_tid == 7u);
	return led_rc;
}

static void test_services(void)
{
	const ulmk_boot_resource_t resources[ULMK_RESOURCE_LIMIT] = {0};
	ulmk_boot_info_t info = { .resources = resources };

	assert(board_services_start(&info) == ULMK_ESRCH && mark == 0x72u);
	info.resource_mask = ULMK_BOARD_RESOURCE(ASCLIN0);
	pinmux_tid = (ulmk_tid_t)ULMK_EPERM;
	assert(board_services_start(&info) == ULMK_EPERM && mark == 0x70u);
	pinmux_tid = 5u;
	console_tid = ULMK_TID_INVALID;
	assert(board_services_start(&info) == ULMK_ENOMEM && mark == 0x72u);
	assert(!messages);
	console_tid = 6u;
	map_fail = true;
	assert(board_services_start(&info) == ULMK_EPERM && mark == 0x71u);
	map_fail = false;
	gpio_tid = ULMK_TID_INVALID;
	assert(board_services_start(&info) == ULMK_ENOMEM && mark == 0x73u);
	gpio_tid = 7u;
	led_rc = ULMK_ETIMEOUT;
	assert(board_services_start(&info) == ULMK_ETIMEOUT && mark == 0x74u);
	assert(messages == 3u);
	if (!setjmp(root_exit)) {
		board_services_init(&info);
		assert(0);
	}
	led_rc = ULMK_OK;
	board_services_init(&info);
	assert(mark == 3u);
}

static void check_pll(int expected)
{
	assert(pll_init_20mhz_200mhz() == expected);
	assert(SCU_TRAPDIS.B.SMUT == 0u);
	assert(MODULE_SCU.WDTCPU[0].CON0.B.ENDINIT && MODULE_SCU.WDTS.CON0.B.ENDINIT);
}

#if ULMK_BOARD_AMP_HOST
static uint64_t amp_ready;
static unsigned int amp_calls;

uint64_t tc275_amp_start(uint64_t ready)
{
	amp_ready = ready;
	amp_calls++;
	return ready | (UINT64_C(1) << 63);
}
#endif

static void check_ready(uint64_t expected)
{
#if ULMK_BOARD_AMP_HOST
	unsigned int calls = amp_calls;

	assert(ulmk_board_ready_resources() == (expected | (UINT64_C(1) << 63)));
	assert(amp_calls == calls + 1u && amp_ready == expected);
#else
	assert(ulmk_board_ready_resources() == expected);
#endif
}

static void test_boot(void)
{
	uint64_t all = ULMK_RESOURCE_PROBE_MASK;

	SCU_CCUCON0.B.LCK = 1u;
	check_pll(BOOT_CCU0);
	SCU_CCUCON0.B.LCK = 0u;
	SCU_CCUCON1.B.LCK = 1u;
	check_pll(BOOT_CCU1);
	SCU_CCUCON1.B.LCK = 0u;
	check_pll(BOOT_XTAL);
	SCU_OSCCON.B.PLLLV = 1u;
	SCU_OSCCON.B.PLLHV = 1u;
	check_pll(BOOT_K2);
	SCU_PLLSTAT.B.K2RDY = 1u;
	check_pll(BOOT_VCO);
	SCU_PLLSTAT.B.VCOLOCK = 1u;
	check_pll(0);
	assert(SCU_PLLCON1.B.K2DIV == 2u && SCU_CCUCON0.B.CLKSEL == 1u);
	ulmk_board_init();
	assert(MODULE_SCU.WDTCPU[0].CON1.B.DR && MODULE_SCU.WDTS.CON1.B.DR);
	assert(!MODULE_SCU.WDTCPU[2].CON1.B.DR);
#if ULMK_CONFIG_ENABLE_SMP
	all &= ~ULMK_BOARD_RESOURCE(STM1);
#endif
	check_ready(all);
	MODULE_CAN.FDR.B.STEP = 1u;
	MODULE_I2C0.FDIVCFG.B.INC = 0u;
	check_ready(all & ~(ULMK_BOARD_RESOURCE(CAN) | ULMK_BOARD_RESOURCE(I2C0)));
	MODULE_CAN.CLC.B.DISS = 1u;
	MODULE_I2C0.CLC1.B.DISS = 1u;
	ulmk_board_init_extra_periphs();
	assert(MODULE_CAN.FDR.B.STEP == 1u && MODULE_I2C0.FDIVCFG.B.INC == 0u);
	assert(MODULE_SCU.WDTCPU[0].CON0.B.ENDINIT && MODULE_SCU.WDTS.CON0.B.ENDINIT);
	MODULE_SCU.WDTCPU[2].CON0.B.REL = 0xabcdu;
	ulmk_board_cpu_wdt_disable_self();
	assert(MODULE_SCU.WDTCPU[2].CON1.B.DR && !MODULE_SCU.WDTCPU[1].CON1.B.DR);
	assert(MODULE_SCU.WDTCPU[2].CON0.B.ENDINIT);
	ulmk_board_cpu_endinit_clear();
	assert(!MODULE_SCU.WDTCPU[2].CON0.B.ENDINIT);
	assert(MODULE_SCU.WDTCPU[0].CON0.B.ENDINIT && MODULE_SCU.WDTS.CON0.B.ENDINIT);
	ulmk_board_cpu_wdt_disable_self();
	assert(!MODULE_SCU.WDTCPU[2].CON0.B.ENDINIT);
	ulmk_board_cpu_endinit_set();
	assert(MODULE_SCU.WDTCPU[2].CON0.B.ENDINIT);
	assert(MODULE_SCU.WDTCPU[2].CON0.B.REL == 0xabcdu);
	ulmk_board_cpu_start(2u, (void (*)(void))0xc0000000u);
	assert(MODULE_CPU2.PC.U == 0xc0000000u && MODULE_CPU2.DBGSR.B.HALT == 2u);
}

int main(void)
{
	map_io(ULMK_DT_PERIPH_BASE, ULMK_DT_PERIPH_SIZE);
	test_boot();
	test_timer(ULMK_PERM_READ);
	MODULE_STM0.TIM0.U = 42u;
	assert(board_timer_now_ticks() == 42u);
	test_services();
#if ULMK_BOARD_AMP_HOST
	assert(amp_calls == 2u);
	puts("TC275 AMP host resource hook: PASS");
#endif
	printf("TC275 %s boot, resource probes, timer and root services: PASS\n",
	       ULMK_CONFIG_ENABLE_SMP ? "SMP" : "UP");
	return 0;
}
