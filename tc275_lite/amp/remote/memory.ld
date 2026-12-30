/* SPDX-License-Identifier: MIT */
ULMK_CSA_POOL_SIZE = 0x2000;
ULMK_KERNEL_STACK_SIZE = 0x1000;
ULMK_ISR_STACK_SIZE = 0x0800;
ULMK_MPU_ALIGN = 64;
HAVE_CSA = 1;
HAVE_SMALL_DATA = 1;
HAVE_IN_PLACE_DATA = 1;

/* The loader grants exactly two identity-mapped CPU2 windows. */
PHDRS {
	code PT_LOAD FLAGS(5);
	ram PT_LOAD FLAGS(6);
}
