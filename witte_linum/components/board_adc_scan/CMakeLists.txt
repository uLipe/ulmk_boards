ulmk_component_register(
	NAME board_adc_scan
	ENABLED OFF
	REQUIRES ulmk_userspace_drivers
	SOURCES src/root_thread.c
	ROOT_THREAD
)
set_property(GLOBAL PROPERTY ULMK_DEVICES_board_adc_scan adc0)
