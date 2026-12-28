/* SPDX-License-Identifier: MIT */
#include "../../board_smp.h"

/* The BSP object also contains the primary PLL and Safety WDT sequence.
 * Only the three CPU-local routines may survive section GC in this image.
 */
void __wrap_ulmk_board_init(void)
{
	ulmk_board_cpu_wdt_disable_self();
}
