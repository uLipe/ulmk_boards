/* SPDX-License-Identifier: MIT */
	.macro address reg, symbol
	movh.a	\reg, hi:\symbol
	lea	\reg, [\reg] lo:\symbol
	.endm

	.section .entry, "ax"
	.global cpu2_start
cpu2_start:
	disable
	mfcr	%d0, 0xfe1c
	and	%d0, %d0, 7
	jne	%d0, 2, .Lpark
	address	%a10, stack_top
	mfcr	%d0, 0xfe04
	mov	%d1, 0x200
	andn	%d0, %d0, %d1
	mtcr	0xfe04, %d0
	isync

	/* Link backwards. Leave two frames beyond LCX for a depletion trap. */
	address	%a2, csa_end
	address	%a3, csa_begin
	mov	%d0, 0
	movh	%d1, 5
.Lframe:
	lea	%a2, [%a2] -64
	st.w	[%a2], %d0
	mov.d	%d0, %a2
	extr.u	%d0, %d0, 6, 16
	or	%d0, %d1
	jne.a	%a2, %a3, .Lframe
	dsync
	mtcr	0xfe38, %d0
	isync
	add	%d0, %d0, 61
	mtcr	0xfe3c, %d0
	isync

	call	ulmk_board_cpu_wdt_disable_self
	call	ulmk_board_cpu_endinit_clear
	address	%a2, traps
	mov.d	%d0, %a2
	mtcr	0xfe24, %d0
	isync
	address	%a2, vectors
	mov.d	%d0, %a2
	mtcr	0xfe20, %d0
	isync
	address	%a2, irq_stack_top
	mov.d	%d0, %a2
	mtcr	0xfe28, %d0
	isync
	call	ulmk_board_cpu_endinit_set
	call	cpu2_online
	mov	%d0, 0
	mtcr	0xfe2c, %d0
	isync
	enable
	isync
	/* Software requests can vector without waking SCU WAIT on TC275. */
.Lidle:
	nop
	j	.Lidle
.Lpark:
	wait
	j	.Lpark

	.section .traps, "ax"
traps:
	.irp class,0,1,2,3,4,5,6,7
	/* Trap class and TIN survive in the remote's diagnostic cache line. */
	address	%a2, trap_marker
	movh	%d0, (0x100 + \class)
	or	%d0, %d15
	st.w	[%a2], %d0
	dsync
	j	.Lpark
	.balign 32
	.endr

	.section .irqs, "ax"
	.global vectors
vectors:
	.rept 10
	j	.Lpark
	.balign 32
	.endr
	.global doorbell_vector
doorbell_vector:
	svlcx
	call	cpu2_doorbell
	rslcx
	nop
	rfe
