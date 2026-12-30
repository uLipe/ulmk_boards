/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <IfxCpu_reg.h>
#include <IfxSrc_reg.h>
#include <IfxStm_reg.h>
#include <amp_elf.h>
#include <amp_topology.h>
#include <ulmk/config.h>
#include <board_config.h>
#include <board_smp.h>
#include <gpsr_route.h>
#include "_clock.h"

_Static_assert(!ULMK_CONFIG_IRQ_ATTACH, "threaded IRQs required");
_Static_assert(AMP_HOST_CPU_COUNT == ULMK_ARCH_NUM_CPU && AMP_HOST_CPU_0 == 0 &&
	       AMP_PEER_COUNT == 1 && AMP_PEER_0_CPU == 2, "CPU2 must be remote");
#if ULMK_CONFIG_ENABLE_SMP
_Static_assert(AMP_HOST_CPU_COUNT == 2 && AMP_HOST_CPU_1 == 1, "CPU0+1 only");
#else
_Static_assert(AMP_HOST_CPU_COUNT == 1, "CPU0 only");
#endif
_Static_assert(AMP_PEER_0_IRQ == ULMK_BOARD_IRQ_KICK_RX &&
	       AMP_PEER_0_DOORBELL == GPSR21 &&
	       AMP_PEER_0_IRQ != ULMK_BOARD_IRQ_STM0 &&
	       AMP_PEER_0_IRQ != ULMK_BOARD_IRQ_IPI &&
	       AMP_PEER_0_IRQ != ULMK_BOARD_IRQ_ASCLIN0_TX &&
	       AMP_PEER_0_IRQ != ULMK_BOARD_IRQ_ASCLIN0_RX, "GPSR IRQ conflict");
_Static_assert(GPSR01 == ULMK_BOARD_SRC_GPSR00 + 4u &&
	       GPSR21 == ULMK_BOARD_SRC_GPSR20 + 4u &&
	       GPSR01 != ULMK_BOARD_SRC_GPSR10 && GPSR21 != ULMK_BOARD_SRC_GPSR10,
	       "reserve SR0 for SMP");
_Static_assert(ULMK_DT_AMP_RING_BASE == AMP_PEER_0_SHARED_BASE &&
	       ULMK_DT_AMP_RING_BASE == AMP_PEER_0_SHARED_REMOTE_BASE &&
	       ULMK_DT_AMP_RING_SIZE == AMP_PEER_0_SHARED_SIZE, "DSPR2 mismatch");
_Static_assert(AMP_PEER_0_CODE_BASE == 0x50100000u &&
	       AMP_PEER_0_CODE_REMOTE_BASE == 0xc0000000u &&
	       AMP_PEER_0_CODE_SIZE == 0x8000u &&
	       AMP_PEER_0_DATA_BASE == 0x50008000u &&
	       AMP_PEER_0_DATA_SIZE == 0x10000u, "CPU2 loader windows");
#ifdef TC275_REMOTE_ULMK
#define BARE_CPU2	false
_Static_assert(AMP_PEER_0_DATA_REMOTE_BASE == AMP_PEER_0_DATA_BASE &&
	       !ULMK_CONFIG_ENABLE_SMP, "CPU2 requires global DSPR and owns STM1");
#else
#define BARE_CPU2	true
_Static_assert(AMP_PEER_0_DATA_REMOTE_BASE == 0xd0008000u, "bare-metal DSPR alias");
_Static_assert(ULMK_BOARD_SRC_STM2_SR0 == (uintptr_t)&SRC_STM2SR0 &&
	       TC275_PACE_IRQ != ULMK_BOARD_IRQ_KICK_RX, "reserve STM2 for pacing");
#endif

__asm__(".pushsection .rodata.cpu2,\"a\"\n"
	".balign 8\n"
	"payload:\n"
	".incbin \"payload.elf\"\n"
	"payload_end:\n"
	".popsection");
extern const uint8_t payload[];
extern const uint8_t payload_end[];

static const struct amp_elf_window windows[] = {
	{ AMP_PEER_0_CODE_REMOTE_BASE, (void *)AMP_PEER_0_CODE_BASE,
	  AMP_PEER_0_CODE_SIZE, AMP_ELF_X },
	{ AMP_PEER_0_DATA_REMOTE_BASE, (void *)AMP_PEER_0_DATA_BASE,
	  AMP_PEER_0_DATA_SIZE, AMP_ELF_W }
};

/* Initialize ECC with full-width stores before the loader's byte stores. */
static void init_ram(uintptr_t base, size_t bytes)
{
	volatile uint64_t *p = (volatile uint64_t *)base;
	size_t i;

	for (i = 0; i < bytes / sizeof(*p); i++) {
		p[i] = 0;
	}
}

/* The SDK probes once, after C runtime setup, before creating the root. */
uint64_t tc275_amp_start(uint64_t ready)
{
	uint32_t entry;
	int rc;

#ifdef TC275_REMOTE_ULMK
	if (!(ready & ULMK_BOARD_RESOURCE(STM1)) ||
	    SRC_STM1SR0.B.SRE || MODULE_STM1.ICR.B.CMP0EN || MODULE_STM1.ICR.B.CMP1EN) {
		return ready;
	}
	ready &= ~ULMK_BOARD_RESOURCE(STM1);
#else
	Ifx_SRC_SRCR pace;

	if (SRC_STM2SR0.B.SRE || MODULE_STM2.ICR.B.CMP0EN || MODULE_STM2.ICR.B.CMP1EN) {
		return ready;
	}
#endif
	if (MODULE_CPU2.DBGSR.B.HALT != 1u || SRC_GPSR21.B.SRE ||
	    SRC_GPSR01.B.SRE || MODULE_STM2.CLC.B.DISS) {
		return ready;
	}
	init_ram(AMP_PEER_0_CODE_BASE, AMP_PEER_0_CODE_SIZE);
	init_ram(AMP_PEER_0_DATA_BASE, AMP_PEER_0_DATA_SIZE);
	init_ram(AMP_PEER_0_SHARED_BASE, AMP_PEER_0_SHARED_SIZE);
	rc = amp_elf_load(payload, (uintptr_t)payload_end - (uintptr_t)payload,
			  AMP_ELF_TRICORE, windows, 2, &entry);
	if (rc != AMP_OK || entry != AMP_PEER_0_CODE_REMOTE_BASE) {
		return ready;
	}
	if (!gpsr_route_prepare(BARE_CPU2)) {
		return ready;
	}
#ifndef TC275_REMOTE_ULMK
	pace = SRC_STM2SR0;
	pace.B.TOS = 0u;
	pace.B.SRE = 0u;
	pace.B.SRPN = TC275_PACE_IRQ;
	pace.B.CLRR = 1u;
	SRC_STM2SR0 = pace;
#endif
	__asm__ volatile("dsync" ::: "memory");
	ulmk_board_cpu_start(AMP_PEER_0_CPU, (void (*)(void))entry);
	return ready | ULMK_BOARD_RESOURCE(AMP_RING) | ULMK_BOARD_RESOURCE(AMP_TIME);
}
