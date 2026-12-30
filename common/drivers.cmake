# SPDX-License-Identifier: MIT
# The DSP/MCU resource catalogue does not imply a dependency on a driver.
if(NOT ULMK_COMP_ulmk_userspace_drivers_ENABLED)
	list(FILTER ULMK_BOARD_SOURCES EXCLUDE REGEX "^drivers/(pwm|i2c)/")
	return()
endif()

set(_drivers "${_ULMK_REPO_ROOT}/../ulmk_userspace_drivers")
if(NOT EXISTS "${_drivers}/cmake/ulmk_component.cmake")
	message(FATAL_ERROR "Selected device profile requires ../ulmk_userspace_drivers")
endif()
list(APPEND ULMK_BOARD_SOURCES "${CMAKE_CURRENT_LIST_DIR}/start.c")
set(ULMK_DRIVER_BINDINGS base=NONE gpio=GPIO uart=UART adc=ADC
	can=CAN pwm=PWM i2c=I2C ${ULMK_EXTRA_DRIVER_BINDINGS})
foreach(_source IN LISTS ULMK_BOARD_SOURCES)
	if("${_source}" MATCHES "^drivers/|^board_services\\.c$|/common/start\\.c$")
		get_filename_component(_file "${_source}" ABSOLUTE BASE_DIR "${ULMK_CHIP_DIR}")
		set_property(SOURCE "${_file}" APPEND PROPERTY INCLUDE_DIRECTORIES
			"${_drivers}/include" "${_drivers}/classes")
		set_property(SOURCE "${_file}" APPEND PROPERTY COMPILE_DEFINITIONS
			ULMK_USERSPACE_DRIVERS=1)
	endif()
endforeach()
