/* tc275_lite/memory.ld — Layer 3 chip input for SAK-TC275TP (3-core SMP).
 * See ulmk/docs/linker_spec.md §9.
 */
/* MEMORY is generated from dts/board.dts. */

ULMK_CSA_POOL_SIZE       = 0x4000;
ULMK_CSA_POOL_CPU1_SIZE  = 0x2000;
ULMK_CSA_POOL_CPU2_SIZE  = 0x2000;
ULMK_KERNEL_STACK_SIZE   = 0x1000;
ULMK_ISR_STACK_SIZE      = 0x0800;
ULMK_MPU_ALIGN           = 64;

HAVE_CSA        = 1;
HAVE_CSA_CPU1   = 1;
HAVE_CSA_CPU2   = 1;
HAVE_SMALL_DATA = 1;
HAVE_BMHD       = 1;
