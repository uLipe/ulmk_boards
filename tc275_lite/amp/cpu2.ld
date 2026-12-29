/* SPDX-License-Identifier: MIT */
OUTPUT_FORMAT("elf32-tricore")
OUTPUT_ARCH(tricore)
ENTRY(cpu2_start)
trap_marker = 0x5001bfc0;

MEMORY {
	PSPR (rx) : ORIGIN = 0xc0000000, LENGTH = 32K
	DSPR (rw) : ORIGIN = 0xd0008000, LENGTH = 64K
}
PHDRS {
	code PT_LOAD FLAGS(5);
	data PT_LOAD FLAGS(6);
}
SECTIONS {
	.text : {
		KEEP(*(.entry))
		. = ALIGN(256);
		KEEP(*(.traps))
		. = ALIGN(512);
		KEEP(*(.irqs))
		*(.text .text.* .rodata .rodata.*)
		. = ALIGN(8);
	} > PSPR :code

	.data : {
		*(.data .data.* .sdata .sdata.*)
	} > DSPR :data
	.bss (NOLOAD) : {
		*(.bss .bss.* .sbss .sbss.* COMMON)
		. = ALIGN(64);
		/* CSA pointers must use global segment 5, not local segment D. */
		csa_begin = . - 0x80000000;
		. += 64 * 64;
		csa_end = . - 0x80000000;
		. += 4096;
		stack_top = .;
		. += 4096;
		irq_stack_top = .;
	} > DSPR :data
	ASSERT(cpu2_start == ORIGIN(PSPR), "unexpected CPU2 entry")
	ASSERT((csa_begin >> 28) == 5, "invalid CSA segment")
	ASSERT((vectors & 255) == 0 && doorbell_vector == (vectors | (10 << 5)),
	       "BIV does not dispatch SRPN 10 to the doorbell")
}
