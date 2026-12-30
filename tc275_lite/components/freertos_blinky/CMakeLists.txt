# SPDX-License-Identifier: MIT
# FreeRTOS blinky: two tasks alternate board LEDs @ 100 ms.

ulmk_component_register(
	NAME         freertos_blinky
	ENABLED      OFF
	REQUIRES     freertos ulmk_userspace_drivers
	SOURCES
		src/root_thread.c
	ROOT_THREAD
)
set_property(GLOBAL PROPERTY ULMK_DEVICES_freertos_blinky base)
