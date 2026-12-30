# SPDX-License-Identifier: MIT
ulmk_component_register(
    NAME         syscall_bench
    ENABLED      OFF
    REQUIRES     ulmk_userspace_drivers
    SOURCES      src/root_thread.c
    ROOT_THREAD
)

if(TARGET ulmk_comp_syscall_bench)
    target_compile_options(ulmk_comp_syscall_bench PRIVATE -O2)
    target_compile_definitions(ulmk_comp_syscall_bench PRIVATE
        BENCH_ROUTER=$<BOOL:${ULMK_CONFIG_SYSCALL_WCET}>
        BENCH_SMP=$<BOOL:${ULMK_CONFIG_ENABLE_SMP}>)
endif()
set_property(GLOBAL PROPERTY ULMK_DEVICES_syscall_bench base)
