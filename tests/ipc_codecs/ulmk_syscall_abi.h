/* SPDX-License-Identifier: MIT */
#ifndef UL_TEST_SYSCALL_ABI_H
#define UL_TEST_SYSCALL_ABI_H

#include <stdlib.h>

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

/* Keep the real ulmk_msg_t and client wrappers. Only EP_CALL is expected. */
int test_call(ulmk_ep_t ep, ulmk_msg_t *msg);

#define ULMK_SYSCALL_0(nr, r) abort()
#define ULMK_SYSCALL_1(nr, a, r) do { (void)(a); abort(); } while (0)
#define ULMK_SYSCALL_2(nr, a, b, r)					\
	do {								\
		if ((nr) != ULMK_SYS_EP_CALL) {				\
			abort();					\
		}							\
		(r) = test_call((uintptr_t)(a), (ulmk_msg_t *)(uintptr_t)(b)); \
	} while (0)
#define ULMK_SYSCALL_3(nr, a, b, c, r)					\
	do { (void)(a); (void)(b); (void)(c); abort(); } while (0)
#define ULMK_SYSCALL_4(nr, a, b, c, d, r)				\
	do { (void)(a); ULMK_SYSCALL_3(nr, b, c, d, r); } while (0)

#endif /* UL_TEST_SYSCALL_ABI_H */
