ulmk_component_register(
    NAME         board_pwm_led
    ENABLED      OFF
    SOURCES
        src/root_thread.c
    REQUIRES     ulmk_userspace_drivers
    ROOT_THREAD
)

set_property(GLOBAL PROPERTY ULMK_DEVICES_board_pwm_led pwm0)
