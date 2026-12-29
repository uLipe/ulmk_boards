# SPDX-License-Identifier: MIT
set(UL_BOARD_ARCH "tricore")
set(ULMK_BOARD_CPU "tc27xx")
set(ULMK_BOARD_CFLAGS
	"-mcpu=${ULMK_BOARD_CPU}"
	"-DULMK_TRICORE_BOOT_CPU=2"
	"-DULMK_ARCH_NUM_CPU=1")
set(ULMK_BOARD_SOURCES local_init.c ../../board_printk_stub.c)
include("${CMAKE_CURRENT_LIST_DIR}/../../drivers/gpsr/gpsr.cmake")
