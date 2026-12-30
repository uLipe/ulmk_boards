/* SPDX-License-Identifier: MIT */
#ifndef UL_GPSR_H
#define UL_GPSR_H

#include <ulmk/microkernel.h>

/* One cold-boot mailbox per image. RX events coalesce into bit zero. */
#define GPSR_CPU0_CPU2	0u
#define GPSR_RX		1u

/* Root only, before releasing the client. The endpoint has boot lifetime.
 * The server binds RX on open so only its thread owns the kick syscall.
 * Closing disables RX permanently for this boot, not the SMP SR0 lines. */
ulmk_tid_t gpsr_init(uint8_t index, ulmk_tid_t client);
int gpsr_open(uint8_t index, ulmk_notif_t events);
int gpsr_kick(uint8_t index);
int gpsr_close(uint8_t index);

#endif
