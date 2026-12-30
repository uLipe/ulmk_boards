/* SPDX-License-Identifier: MIT */
#ifndef UL_TEST_BOARD_LL_H
#define UL_TEST_BOARD_LL_H

#include_next <board_ll.h>

void test_barrier(void);
uint8_t test_pop(volatile void *address);

#undef __DSB
#define __DSB() test_barrier()
#undef READ_REG
#define READ_REG(reg) (sizeof(reg) == 1u ? test_pop(&(reg)) : (reg))

#endif
