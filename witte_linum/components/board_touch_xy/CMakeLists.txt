ulmk_component_register(
	NAME board_touch_xy
	ENABLED OFF
	SOURCES src/root_thread.c
	REQUIRES ulmk_userspace_drivers
	ROOT_THREAD
)
set_property(GLOBAL PROPERTY ULMK_DEVICES_board_touch_xy input0)
