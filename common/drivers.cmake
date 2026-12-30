# SPDX-License-Identifier: MIT
# Common servers are built without vendor headers. The wire format for I2C
# still comes from the selected board, not from a global include directory.
set(_common_dir "${CMAKE_CURRENT_LIST_DIR}")
list(APPEND ULMK_BOARD_SOURCES
	"${_common_dir}/i2c/server.c"
	"${_common_dir}/pwm/server.c")
set_property(SOURCE "${_common_dir}/i2c/server.c" APPEND PROPERTY INCLUDE_DIRECTORIES
	"${ULMK_CHIP_DIR}/drivers/i2c/src")
