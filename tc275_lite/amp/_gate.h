/* SPDX-License-Identifier: MIT */
#ifndef UL_TC275_GATE_H
#define UL_TC275_GATE_H

#include <stdint.h>
#include <ulmk/config.h>
#include <amp_stream.h>
#include <ulmk_assymetric.h>
#include <amp_topology.h>
#include <board_config.h>
#include <drivers/gpsr/src/_route.h>

#define GATE_IRQ	AMP_PEER_0_IRQ
#define GATE_DEPTH	4u
#define GATE_BYTES	(AMP_PEER_0_SHARED_SIZE - AMP_ALIGNMENT)
#define GATE_TRACE	(*(volatile uint32_t *)(AMP_PEER_0_SHARED_BASE + GATE_BYTES))
#define GATE_PROBE	(*(volatile uint32_t *)(AMP_PEER_0_SHARED_BASE + GATE_BYTES + 4u))
#define GATE_PULSES	32u
#define STREAM_OFFSET	8192u
#define STREAM_BYTES	(GATE_BYTES - STREAM_OFFSET)
#define STREAM_OP	30u
#define STREAM_FRAMES	48u
#define STREAM_BLOCK	(STREAM_FRAMES * 2u * sizeof(int16_t))
#define STREAM_PERIOD	(ULMK_BOARD_FSTM_HZ / 1000u)
#define STREAM_ROUNDS	256u
#define STM2_REG(off)	(*(volatile uint32_t *)(ULMK_DT_STM2_BASE + (off)))
#define STM2_TIM0	STM2_REG(0x10u)
#define STM2_CMP0	STM2_REG(0x30u)
#define STM2_CMCON	STM2_REG(0x38u)
#define STM2_ICR	STM2_REG(0x3cu)
#define STM2_ISCR	STM2_REG(0x40u)
#define STM_CMP0EN	(1u << 0)
#define STM_CMP0IRR	(1u << 0)
#ifdef GATE_DUAL
#include "_dual.h"
#else
#define STM_LEAD	500u
#define PACE_IRQ	11u
#define PACE_BIT	1u
#endif
#define GATE_RESOURCES	(ULMK_BOARD_RESOURCE(AMP_RING) | ULMK_BOARD_RESOURCE(AMP_TIME))

_Static_assert(AMP_HOST_CPU_COUNT == ULMK_ARCH_NUM_CPU && AMP_HOST_CPU_0 == 0 &&
	       AMP_PEER_COUNT == 1 && AMP_PEER_0_CPU == 2, "CPU2 must be remote");
#if ULMK_CONFIG_ENABLE_SMP
_Static_assert(AMP_HOST_CPU_COUNT == 2 && AMP_HOST_CPU_1 == 1, "CPU0+1 only");
#else
_Static_assert(AMP_HOST_CPU_COUNT == 1, "CPU0 only");
#endif
_Static_assert(GATE_IRQ != ULMK_BOARD_IRQ_STM0 && GATE_IRQ != ULMK_BOARD_IRQ_IPI &&
	       GATE_IRQ != ULMK_BOARD_IRQ_ASCLIN0_TX && GATE_IRQ != ULMK_BOARD_IRQ_ASCLIN0_RX,
	       "gate IRQ collides with a host IRQ");
_Static_assert(GPSR01 == ULMK_BOARD_SRC_GPSR00 + 4u &&
	       GPSR21 == ULMK_BOARD_SRC_GPSR20 + 4u &&
	       GPSR01 != ULMK_BOARD_SRC_GPSR10 && GPSR21 != ULMK_BOARD_SRC_GPSR10,
	       "reserve SR0 for SMP");
_Static_assert(GATE_IRQ == 10 && GATE_IRQ == ULMK_BOARD_IRQ_KICK_RX &&
	       AMP_PEER_0_DOORBELL == GPSR21, "CPU2 vector is GPSR21 / SRPN 10");
_Static_assert(ULMK_DT_AMP_TIME_BASE == ULMK_DT_STM2_BASE + 0x10u &&
	       ULMK_DT_AMP_TIME_SIZE == 0x38u, "STM2 window mismatch");
_Static_assert(ULMK_DT_AMP_RING_BASE == AMP_PEER_0_SHARED_BASE &&
	       ULMK_DT_AMP_RING_BASE == AMP_PEER_0_SHARED_REMOTE_BASE &&
	       ULMK_DT_AMP_RING_SIZE == AMP_PEER_0_SHARED_SIZE, "DSPR2 mismatch");
_Static_assert(AMP_PEER_0_SHARED_BASE + GATE_BYTES == 0x5001bfc0u,
	       "check trap_marker in cpu2.ld");
_Static_assert(GATE_BYTES > STREAM_OFFSET && STREAM_OFFSET % AMP_ALIGNMENT == 0 &&
	       STREAM_BLOCK == 192 && STREAM_PERIOD == 100000, "invalid stream layout");

static inline struct amp_stream_config stream_profile(void)
{
	return (struct amp_stream_config){
		.block_bytes = STREAM_BLOCK, .period_ticks = STREAM_PERIOD,
		.deadline_ticks = STREAM_PERIOD, .depth = GATE_DEPTH,
		.policy = AMP_STREAM_FAIL
	};
}

#endif
