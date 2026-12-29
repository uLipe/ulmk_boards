/* SPDX-License-Identifier: MIT */
#ifndef UL_GPSR_TEST_ABI_H
#define UL_GPSR_TEST_ABI_H

/* Keep the SDK result layouts, replace only the trap instruction. */
#include_next <ulmk_syscall_abi.h>
#undef ULMK_SYSCALL_0
#undef ULMK_SYSCALL_1
#undef ULMK_SYSCALL_2
#undef ULMK_SYSCALL_3
#undef ULMK_SYSCALL_4

int mock_trap(int nr, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d);

#define ULMK_SYSCALL_0(n, r) ULMK_SYSCALL_1(n, 0, r)
#define ULMK_SYSCALL_1(n, a, r) ULMK_SYSCALL_2(n, a, 0, r)
#define ULMK_SYSCALL_2(n, a, b, r) ULMK_SYSCALL_3(n, a, b, 0, r)
#define ULMK_SYSCALL_3(n, a, b, c, r) ULMK_SYSCALL_4(n, a, b, c, 0, r)
#define ULMK_SYSCALL_4(n, a, b, c, d, r) \
	((r) = mock_trap(n, (uintptr_t)(a), (uintptr_t)(b), (uintptr_t)(c), (uintptr_t)(d)))

#endif
