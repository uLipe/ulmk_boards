/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <amp_elf.h>
#include <ulmk/config.h>
#include <board_smp.h>
#include "_gate.h"

#define REG(addr)	(*(volatile uint32_t *)(addr))
#define SRC_ENABLE	(1u << 10)
#define SRC_CLEAR	(1u << 25)

_Static_assert(!ULMK_CONFIG_IRQ_ATTACH, "threaded IRQs required");
#ifndef GATE_DUAL
_Static_assert(AMP_PEER_0_CODE_BASE == 0x50100000u &&
	       AMP_PEER_0_CODE_REMOTE_BASE == 0xc0000000u &&
	       AMP_PEER_0_CODE_SIZE == 0x8000u &&
	       AMP_PEER_0_DATA_BASE == 0x50008000u &&
	       AMP_PEER_0_DATA_REMOTE_BASE == 0xd0008000u &&
	       AMP_PEER_0_DATA_SIZE == 0x10000u, "check cpu2.ld");
#endif

__asm__(".pushsection .rodata.cpu2,\"a\"\n"
	".balign 8\n"
	"payload:\n"
	".incbin \"" GATE_PAYLOAD "\"\n"
	"payload_end:\n"
	".popsection");
extern const uint8_t payload[];
extern const uint8_t payload_end[];
extern uint64_t __real_ulmk_board_ready_resources(void);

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
uint64_t __wrap_ulmk_board_ready_resources(void)
{
	uint64_t ready = __real_ulmk_board_ready_resources();
	uint32_t entry;
	bool bare_cpu2;
	int rc;

#ifdef GATE_DUAL
	if (!(ready & ULMK_BOARD_RESOURCE(STM1)) ||
	    (REG(ULMK_BOARD_SRC_STM1_SR0) & SRC_ENABLE) ||
	    (REG(ULMK_BOARD_STM1_BASE + 0x3cu) & 0x11u)) {
		return ready;
	}
	ready &= ~ULMK_BOARD_RESOURCE(STM1);
	bare_cpu2 = false;
#else
	if ((REG(ULMK_BOARD_SRC_STM2_SR0) & SRC_ENABLE) || (STM2_ICR & 0x11u)) {
		return ready;
	}
	bare_cpu2 = true;
#endif
	if ((REG(ULMK_BOARD_CPU2_DBGSR) & 6u) != 2u ||
	    ((REG(GPSR21) | REG(GPSR01)) & SRC_ENABLE) ||
	    (REG(ULMK_DT_STM2_BASE) & 2u)) {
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
	if (!gpsr_route_prepare(bare_cpu2)) {
		return ready;
	}
#ifndef GATE_DUAL
	REG(ULMK_BOARD_SRC_STM2_SR0) =
		(REG(ULMK_BOARD_SRC_STM2_SR0) & ~0x1cffu) | PACE_IRQ | SRC_CLEAR;
#endif
	__asm__ volatile("dsync" ::: "memory");
	ulmk_board_cpu_start(2u, (void (*)(void))entry);
	return ready | GATE_RESOURCES;
}
