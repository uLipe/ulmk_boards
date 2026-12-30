/* SPDX-License-Identifier: MIT */
#ifndef UL_TEST_SYSCALL_ABI_H
#define UL_TEST_SYSCALL_ABI_H

typedef struct {
	ulmk_msg_t msg;
	ulmk_tid_t sender;
	uint32_t notif_bits;
	int is_notif;
} ulmk_recv_or_notif_result_t;

typedef struct {
	const ulmk_msg_t *reply;
	ulmk_msg_t *next;
	ulmk_tid_t *next_sender;
} ulmk_reply_recv_args_t;

uint32_t test_syscall(uint32_t nr, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d);

#define ULMK_SYSCALL_4(nr, a, b, c, d, r) \
	((r) = test_syscall(nr, (uintptr_t)(a), (uintptr_t)(b), (uintptr_t)(c), (uintptr_t)(d)))
#define ULMK_SYSCALL_3(nr, a, b, c, r) ULMK_SYSCALL_4(nr, a, b, c, 0, r)
#define ULMK_SYSCALL_2(nr, a, b, r) ULMK_SYSCALL_3(nr, a, b, 0, r)
#define ULMK_SYSCALL_1(nr, a, r) ULMK_SYSCALL_2(nr, a, 0, r)
#define ULMK_SYSCALL_0(nr, r) ULMK_SYSCALL_1(nr, 0, r)

#endif
