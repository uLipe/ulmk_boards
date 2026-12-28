/* SPDX-License-Identifier: MIT */
#ifndef UL_TC275_DUAL_H
#define UL_TC275_DUAL_H

#include <stdint.h>
#include <amp_topology.h>
#include <ulmk/microkernel.h>

#define GATE_REPLY_SRC		(AMP_PEER_0_DOORBELL + 4u)
#define STM_LEAD		5000u
#define DUAL_CMCON		0x001f001fu
#define DUAL_CMP1_CLEAR		(1u << 2)
#define DUAL_CMP1_SR1		((1u << 4) | (1u << 6))
#define DUAL_READY		0x554c4d32u
#define DUAL_QUEUE_BYTES	8192u
#define DUAL_HOST_ARMED		(*(volatile uint32_t *)0x5001bffcu)

/* CPU2 owns progress. Only CPU0 publishes the separate SR1 armed flag. */
struct dual_progress {
	uint32_t stage;
	uint32_t sleeps;
	uint32_t elapsed;
	uint32_t calls;
};

#define DUAL_PROGRESS	((volatile struct dual_progress *)0x5001bfc0u)

_Static_assert(AMP_HOST_CPU_COUNT == 1 && AMP_HOST_CPU_0 == 0 &&
	       AMP_PEER_0_CPU == 2 && AMP_PEER_0_IRQ == 10 &&
	       GATE_REPLY_SRC == 0xf00384a4u, "dual requires UP and STM2 SR0/SR1");
_Static_assert(AMP_PEER_0_CODE_BASE == 0x50100000u &&
	       AMP_PEER_0_CODE_REMOTE_BASE == 0xc0000000u &&
	       AMP_PEER_0_CODE_SIZE == 0x8000u &&
	       AMP_PEER_0_DATA_BASE == 0x50008000u &&
	       AMP_PEER_0_DATA_REMOTE_BASE == AMP_PEER_0_DATA_BASE &&
	       AMP_PEER_0_DATA_SIZE == 0x10000u &&
	       AMP_PEER_0_SHARED_BASE == 0x50018000u &&
	       AMP_PEER_0_SHARED_REMOTE_BASE == AMP_PEER_0_SHARED_BASE &&
	       AMP_PEER_0_SHARED_SIZE == 0x4000u, "dual address map mismatch");

#ifndef ULMK_TRICORE_BOOT_CPU
int dual_wait(ulmk_notif_t events, uint32_t timeout);
int dual_boot_wait(ulmk_notif_t events);
int dual_check_ipc(uint32_t expected);
#endif

#endif
