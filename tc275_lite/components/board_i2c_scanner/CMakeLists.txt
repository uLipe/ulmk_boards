ulmk_component_register(
    NAME         board_i2c_scanner
    ENABLED      OFF
    SOURCES
        src/root_thread.c
    REQUIRES     ulmk_userspace_drivers
    ROOT_THREAD
)

set_property(GLOBAL PROPERTY ULMK_DEVICES_board_i2c_scanner i2c0)
