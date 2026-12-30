ulmk_component_register(
    NAME         smp_can_demo
    ENABLED      OFF
    REQUIRES     ulmk_userspace_drivers
    SOURCES
        src/root_thread.c
    ROOT_THREAD
)
set_property(GLOBAL PROPERTY ULMK_DEVICES_smp_can_demo can0)
