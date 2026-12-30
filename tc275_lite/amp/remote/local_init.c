/* SPDX-License-Identifier: MIT */
#include "../../board_smp.h"

/* CPU0 already initialized shared clocks, RAM and the safety watchdog. */
void ulmk_board_init(void)
{
	ulmk_board_cpu_wdt_disable_self();
}
