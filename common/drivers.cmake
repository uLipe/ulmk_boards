# SPDX-License-Identifier: MIT
# A bare kernel needs neither the driver tree nor the board's user services.
set(_drivers "${_ULMK_REPO_ROOT}/../ulmk_userspace_drivers")
if(NOT ULMK_COMP_ulmk_userspace_drivers_ENABLED)
	if(NOT (ULMK_AMP_CONSOLE OR ULMK_COMP_hello_world_ENABLED OR ULMK_COMP_ping_pong_ENABLED))
		list(FILTER ULMK_BOARD_SOURCES EXCLUDE REGEX "^drivers/|^board_(services|console|leds)\\.c$")
		return()
	endif()
	# Console-only images use the same server code without a device registry.
	list(FILTER ULMK_BOARD_SOURCES EXCLUDE REGEX "^drivers/(adc|button|can|display|dma|i2c|pwm|qspi|touch|uart)/")
	set(ULMK_INTERNAL_SERVICES "")
	list(APPEND ULMK_BOARD_SOURCES "${_drivers}/classes/gpio/client.c"
		"${_drivers}/classes/gpio/server.c")
	if(IS_DIRECTORY "${ULMK_CHIP_DIR}/drivers/asclin")
		list(APPEND ULMK_BOARD_SOURCES "${_drivers}/classes/uart/client.c"
			"${_drivers}/classes/uart/server.c")
	endif()
else()
	set(ULMK_DRIVER_BINDINGS base=NONE gpio=GPIO uart=UART adc=ADC
		can=CAN pwm=PWM i2c=I2C ${ULMK_EXTRA_DRIVER_BINDINGS})
endif()

if(NOT EXISTS "${_drivers}/cmake/ulmk_component.cmake")
	message(FATAL_ERROR "Selected device profile requires ../ulmk_userspace_drivers")
endif()
foreach(_service IN ITEMS pinmux ${ULMK_INTERNAL_SERVICES})
	list(APPEND ULMK_BOARD_SOURCES "${_drivers}/services/${_service}/client.c"
		"${_drivers}/services/${_service}/server.c")
endforeach()
foreach(_source IN LISTS ULMK_BOARD_SOURCES)
	if("${_source}" MATCHES "^drivers/|^board_services\\.c$|/(services|classes)/")
		get_filename_component(_file "${_source}" ABSOLUTE BASE_DIR "${ULMK_CHIP_DIR}")
		set_property(SOURCE "${_file}" APPEND PROPERTY INCLUDE_DIRECTORIES
			"${_drivers}/include" "${_drivers}/classes" "${_drivers}/services")
		if(ULMK_COMP_ulmk_userspace_drivers_ENABLED)
			set_property(SOURCE "${_file}" APPEND PROPERTY COMPILE_DEFINITIONS
				ULMK_USERSPACE_DRIVERS=1)
		endif()
	endif()
endforeach()
