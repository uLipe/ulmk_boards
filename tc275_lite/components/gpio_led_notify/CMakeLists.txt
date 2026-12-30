ulmk_component_register(
    NAME         gpio_led_notify
    ENABLED      OFF
    REQUIRES     ulmk_userspace_drivers
    SOURCES
        src/root_thread.c
    ROOT_THREAD
)
set_property(GLOBAL PROPERTY ULMK_DEVICES_gpio_led_notify gpio0 input0)
