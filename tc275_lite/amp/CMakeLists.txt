# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20)
set(ULMK "/workspace")
set(BSP "/board")
set(AMP "/amp")
set(ULMK_CHIP_DIR "${BSP}")
set(CMAKE_TOOLCHAIN_FILE "${ULMK}/cmake/toolchain-tricore-gcc.cmake")
project(tc275_amp LANGUAGES C ASM)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(PROFILE UP CACHE STRING "Host and CPU2 configuration")
set_property(CACHE PROFILE PROPERTY STRINGS UP SMP2 DUAL-UP)
set(out "${CMAKE_CURRENT_BINARY_DIR}")
set(dual "${CMAKE_CURRENT_SOURCE_DIR}/dual_ulmk")
include(cmake/profile.cmake)
include(cmake/sdk.cmake)

set(BUILD_TESTING OFF)
add_subdirectory("${AMP}" amp)
foreach(lib IN ITEMS amp_core amp_host amp_remote)
	target_compile_options(${lib} PRIVATE -mcpu=tc27xx -Os -fno-data-sections)
endforeach()

board_sdk(host "${out}/board" "${out}/sdk" "${smp}")
if("${PROFILE}" STREQUAL "DUAL-UP")
	board_sdk(cpu2 "${dual}" "${out}/cpu2-sdk" 0)
	# Only local watchdog and EndInit routines are pulled from the host BSP.
	# Cross-module optimization keeps the remote below the 32 KiB PSPR limit.
	add_custom_command(OUTPUT board_init.c.obj
		COMMAND tricore-elf-ar x sdk/libulmk_board.a board_init.c.obj
		DEPENDS host_build "${out}/sdk/libulmk_board.a" VERBATIM)
	add_executable(cpu2 board_init.c.obj dual_ulmk/remote.c "${AMP}/core/message.c"
		"${AMP}/core/virtio/virtqueue.c")
	target_link_libraries(cpu2 PRIVATE cpu2_sdk)
	target_compile_options(cpu2 PRIVATE -flto)
	# TriCore LTO otherwise emits orphan .<variable> sections in kernel RAM.
	target_link_options(cpu2 PRIVATE -flto -fno-data-sections -Wl,-u,amp_recv,-u,amp_send
		-Wl,--wrap=ulmk_board_init)
else()
	add_executable(cpu2 startup.S cpu2.c "${BSP}/drivers/gpsr/src/route.c")
	include("${BSP}/deps/illd.cmake")
	set_property(SOURCE "${BSP}/drivers/gpsr/src/route.c"
		APPEND PROPERTY INCLUDE_DIRECTORIES ${ULMK_BOARD_ILLD_INCLUDES})
	target_link_libraries(cpu2 PRIVATE amp::core "${out}/sdk/libulmk_board.a" gcc)
	target_include_directories(cpu2 PRIVATE "${out}/sdk/generated")
	target_link_options(cpu2 PRIVATE -nostdlib "-T${CMAKE_CURRENT_SOURCE_DIR}/cpu2.ld")
	set_property(TARGET cpu2 PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/cpu2.ld")
endif()
add_dependencies(cpu2 host_build)
target_compile_definitions(cpu2 PRIVATE ULMK_TRICORE_BOOT_CPU=2)
add_custom_command(OUTPUT payload.elf
	COMMAND tricore-elf-strip -s "$<TARGET_FILE:cpu2>" -o payload.elf
	DEPENDS cpu2 VERBATIM)

add_executable(host boot.c host.c "${BSP}/board_wdt_early.S")
set_source_files_properties(boot.c PROPERTIES OBJECT_DEPENDS "${out}/payload.elf")
target_compile_definitions(host PRIVATE GATE_PAYLOAD="payload.elf")
target_link_libraries(host PRIVATE amp::host host_sdk)
target_link_options(host PRIVATE -Wl,--wrap=ulmk_board_ready_resources,-u,_ulmk_bmhd)
if("${PROFILE}" STREQUAL "DUAL-UP")
	target_sources(host PRIVATE dual_ulmk/dual_host.c)
	target_compile_definitions(host PRIVATE GATE_DUAL)
	target_include_directories(host PRIVATE "${BSP}" "${dual}" "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
foreach(image IN ITEMS host cpu2)
	set_target_properties(${image} PROPERTIES SUFFIX ".elf")
	target_include_directories(${image} PRIVATE "${AMP}/include" "${out}"
		"${ULMK}/include" "${ULMK}/arch/tricore/include" "${BSP}/drivers/gpsr/include" "${BSP}")
	target_compile_definitions(${image} PRIVATE "ULMK_ARCH_NUM_CPU=${cores}")
	target_compile_options(${image} PRIVATE -mcpu=tc27xx -Os -g -ffreestanding
		-ffunction-sections -fno-data-sections -Wall -Wextra -Werror)
	target_link_options(${image} PRIVATE -mcpu=tc27xx -Os "-Wl,-Map=${image}.map")
endforeach()
add_custom_target(preflight ALL
	COMMAND "${Python3_EXECUTABLE}" "${BSP}/scripts/elf-flash-hex.py" host.elf host.hex
	COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/verify.py" "${PROFILE}"
	DEPENDS host VERBATIM)
