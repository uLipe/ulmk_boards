ulmk_component_register(
    NAME         smp_tps_pwm
    ENABLED      OFF
    SOURCES
        src/root_thread.c
    REQUIRES     ulmk_userspace_drivers
    ROOT_THREAD
)

set_property(GLOBAL PROPERTY ULMK_DEVICES_smp_tps_pwm adc0 pwm0)
