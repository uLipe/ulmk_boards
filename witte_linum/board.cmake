# SPDX-License-Identifier: MIT
#
# witte_linum/board.cmake — Witte Technology Linum (STM32H753ZI).

# doc:start cpu
set(UL_BOARD_ARCH "arm")
set(UL_BOARD_USES_COMMON 1)
set(ULMK_BOARD_CPU "cortex-m7")

# The H753 FPU is double precision (fpv5-d16), which is also what CubeIDE
# emits — matching it keeps SDK consumers from having to retune the project.
# ABI follows ULMK_CONFIG_FPU.
include("${_ULMK_REPO_ROOT}/cmake/arm_fpu.cmake")
ulmk_arm_float_flags(cortex-m7 fpv5-d16)
# doc:end cpu

include("${CMAKE_CURRENT_LIST_DIR}/deps/stm32ll.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/deps/rtt.cmake")

# Device select for stm32h7xx.h / LL headers (also in stm32_conf.h).
set(ULMK_BOARD_CFLAGS "-DSTM32H753xx" "-DRTT_USE_ASM=0")

set(ULMK_BOARD_SOURCES
	board_init.c
	board_system.c
	board_rtt.c
	board_printk.c
	board_services.c
	board_cache.c
	board_console.c
	board_timer.c
	board_leds.c
	board_sdram.c
	board_hil.c
	drivers/pinmux/src/hardware.c
	drivers/pinmux/src/server.c
	drivers/gpio/src/hardware.c
	drivers/gpio/src/server.c
	drivers/gpio/src/client.c
	drivers/uart/src/hardware.c
	drivers/uart/src/server.c
	drivers/uart/src/client.c
	drivers/pwm/src/hardware.c
	drivers/pwm/src/server.c
	drivers/pwm/src/client.c
	drivers/can/src/hardware.c
	drivers/can/src/server.c
	drivers/can/src/client.c
	# doc:start adc-sources
	drivers/adc/src/hardware.c
	drivers/adc/src/server.c
	drivers/adc/src/client.c
	# doc:end adc-sources
	drivers/dma/src/hardware.c
	drivers/dma/src/server.c
	drivers/display/src/hardware.c
	drivers/display/src/server.c
	drivers/display/src/client.c
	drivers/i2c/src/hardware.c
	drivers/i2c/src/server.c
	drivers/i2c/src/client.c
	drivers/touch/src/hardware.c
	drivers/touch/src/server.c
	drivers/touch/src/client.c
	drivers/qspi/src/hardware.c
	drivers/qspi/src/server.c
	drivers/qspi/src/client.c
	${ULMK_BOARD_STM32_SOURCES}
)

set(ULMK_BOARD_INCLUDES
	"${CMAKE_CURRENT_LIST_DIR}/drivers/pinmux/include"
	"${CMAKE_CURRENT_LIST_DIR}/drivers/gpio/include"
	"${CMAKE_CURRENT_LIST_DIR}/drivers/uart/include"
	"${CMAKE_CURRENT_LIST_DIR}/drivers/pwm/include"
	"${CMAKE_CURRENT_LIST_DIR}/drivers/can/include"
	"${CMAKE_CURRENT_LIST_DIR}/drivers/adc/include"
	"${CMAKE_CURRENT_LIST_DIR}/drivers/dma/include"
	"${CMAKE_CURRENT_LIST_DIR}/drivers/display/include"
	"${CMAKE_CURRENT_LIST_DIR}/drivers/i2c/include"
	"${CMAKE_CURRENT_LIST_DIR}/drivers/touch/include"
	"${CMAKE_CURRENT_LIST_DIR}/drivers/qspi/include"
	"${CMAKE_CURRENT_LIST_DIR}"
)

# Applications only need the public interfaces, not the Cube and RTT SDKs.
foreach(_src IN LISTS ULMK_BOARD_SOURCES)
	if("${_src}" MATCHES "^drivers/.*/(client|server)\\.c$")
		continue()
	endif()
	get_filename_component(_file "${_src}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_LIST_DIR}")
	set_property(SOURCE "${_file}" APPEND PROPERTY INCLUDE_DIRECTORIES
		${ULMK_BOARD_STM32_INCLUDES})
endforeach()

# doc:start bindings
set(ULMK_EXTRA_DRIVER_BINDINGS screen=SCREEN touch=INPUT qspi=CUSTOM)
set(ULMK_INTERNAL_SERVICES dma)
include("${CMAKE_CURRENT_LIST_DIR}/../common/drivers.cmake")
# doc:end bindings
