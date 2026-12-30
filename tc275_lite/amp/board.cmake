# SPDX-License-Identifier: MIT
set(bsp "@BSP@")
# Resolve driver-private includes against the kit, then use the AMP inventory.
set(ULMK_CHIP_DIR "${bsp}")
set(ULMK_AMP_CONSOLE ON)
include("${bsp}/board.cmake")
set(ULMK_CHIP_DIR "${CMAKE_CURRENT_LIST_DIR}")

# Override the BSP's guarded three-core default in both SDK archives.
if("${ULMK_CONFIG_ENABLE_SMP}" STREQUAL "1")
	list(APPEND ULMK_BOARD_CFLAGS "-DULMK_ARCH_NUM_CPU=2")
elseif("${ULMK_CONFIG_ENABLE_SMP}" STREQUAL "0")
	list(APPEND ULMK_BOARD_CFLAGS "-DULMK_ARCH_NUM_CPU=1")
else()
	message(FATAL_ERROR "TC275 AMP requires an explicit 0/1 SMP selection")
endif()

# Resolve relative inputs against the physical kit, not the generated inventory.
list(TRANSFORM ULMK_BOARD_SOURCES PREPEND "${bsp}/" REGEX "^[^/]")
set_property(SOURCE "${bsp}/board_init.c" APPEND PROPERTY
	COMPILE_DEFINITIONS ULMK_BOARD_AMP_HOST=1)
set_source_files_properties("${bsp}/board_init.c" "${bsp}/board_cpu.c"
	PROPERTIES COMPILE_OPTIONS "-Os")
include("${bsp}/drivers/gpsr/gpsr.cmake")
