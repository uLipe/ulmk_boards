/* witte_linum/memory.ld — STM32H753ZI Layer 3 chip input. */
/* MEMORY is generated from dts/board.dts. */

ULMK_KERNEL_STACK_SIZE = 0x1000;
ULMK_ISR_STACK_SIZE    = 0x0800;
ULMK_MPU_ALIGN         = 32;

/* PMSAv7 power-of-two regions: see linker/kernel/user_ram_start.ld.in. */
/* One eighth of flash: large userspace images can use the last seven subregions. */
ULMK_USER_TEXT_ALIGN   = 0x40000;
ULMK_USER_RAM_ALIGN    = 0x8000;

HAVE_CSA        = 0;
HAVE_SMALL_DATA = 0;
HAVE_BMHD       = 0;
