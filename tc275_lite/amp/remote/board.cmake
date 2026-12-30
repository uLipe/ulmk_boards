# SPDX-License-Identifier: MIT
set(UL_BOARD_ARCH "tricore")
set(ULMK_BOARD_CPU "tc27xx")
set(ULMK_BOARD_CFLAGS
	"-mcpu=${ULMK_BOARD_CPU}"
	"-DULMK_TRICORE_BOOT_CPU=2"
	"-DULMK_ARCH_NUM_CPU=1")
get_filename_component(bsp "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(ULMK_BOARD_SOURCES local_init.c "${bsp}/board_cpu.c" "${bsp}/board_printk_stub.c")
include("${bsp}/drivers/gpsr/gpsr.cmake")
set_source_files_properties("${bsp}/board_cpu.c" PROPERTIES
	INCLUDE_DIRECTORIES "${ULMK_BOARD_ILLD_INCLUDES}" COMPILE_OPTIONS "-Os")
