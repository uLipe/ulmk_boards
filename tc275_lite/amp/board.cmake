# SPDX-License-Identifier: MIT
include("/board/board.cmake")

# Override the BSP's guarded three-core default in both SDK archives.
if("${ULMK_CONFIG_ENABLE_SMP}" STREQUAL "1")
	list(APPEND ULMK_BOARD_CFLAGS "-DULMK_ARCH_NUM_CPU=2")
elseif("${ULMK_CONFIG_ENABLE_SMP}" STREQUAL "0")
	list(APPEND ULMK_BOARD_CFLAGS "-DULMK_ARCH_NUM_CPU=1")
else()
	message(FATAL_ERROR "TC275 AMP requires an explicit 0/1 SMP selection")
endif()

set(ULMK_BOARD_SOURCES
	/board/bmhd.c
	/board/board_wdt_early.S
	/board/board_init.c
	/board/board_printk_stub.c
	/board/board_hil.c
	/board/board_console.c
	/board/drivers/asclin/src/server.c
	/board/drivers/asclin/src/client.c
	/board/drivers/pinmux/src/server.c
	/board/drivers/pinmux/src/client.c)
# CPU2 reuses the watchdog/EndInit routines in its 32 KiB PSPR.
set_source_files_properties("/board/board_init.c" PROPERTIES COMPILE_OPTIONS "-Os")
include("/board/drivers/gpsr/gpsr.cmake")
