# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20)

ulmk_component_register(
	NAME my_can
	ENABLED OFF
	REQUIRES ulmk_userspace_drivers
	SOURCES root_thread.c
	ROOT_THREAD
)
if(NOT TARGET ulmk_comp_my_can)
	return()
endif()

get_filename_component(kit "${ULMK_CHIP_DIR}" NAME)
if("${kit}" STREQUAL "tc275_lite")
	set(profile can0)
elseif("${kit}" STREQUAL "witte_linum")
	set(profile can0 can1)
else()
	message(FATAL_ERROR "No CAN profile for ${kit}")
endif()

set_property(GLOBAL PROPERTY ULMK_DEVICES_my_can ${profile})
list(GET profile -1 receiver)
target_compile_definitions(ulmk_comp_my_can PRIVATE RX_PATH="/dev/${receiver}")
