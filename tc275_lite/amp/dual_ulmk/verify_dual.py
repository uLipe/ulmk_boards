# SPDX-License-Identifier: MIT
"""Additional checks for the independent CPU2 SDK image, before any HIL."""
import json
from pathlib import Path
import subprocess


def check_remote(out, nm, require):
    sdk = out / "cpu2-sdk"
    units = json.loads((sdk / "compile_commands.json").read_text())
    flags = {"-DULMK_TRICORE_BOOT_CPU=2", "-DULMK_ARCH_NUM_CPU=1"}
    require({"startup.S", "vectors.S", "arch.c"} <= {Path(u["file"]).name for u in units},
            "missing TriCore sources")
    for unit in units:
        require(flags <= set(unit["command"].split()), f"wrong CPU profile: {unit['file']}")
    resources = (sdk / "generated/ulmk/resources.h").read_text()
    require("USER_HEAP" not in resources, "host heap exposed to CPU2")
    for name in ("ulmk_board_init", "ulmk_board_wdt_disable_early", "ulmk_board_cpu_start",
                 "ulmk_board_ready_resources", "pll_init_20mhz_200mhz", "wdt_disable_safety",
                 "_ulmk_cpu1_start", "_ulmk_cpu2_start", "_ulmk_bmhd"):
        require(name not in nm, f"primary-only code in CPU2: {name}")
    for name in ("__wrap_ulmk_board_init", "ulmk_board_cpu_wdt_disable_self",
                 "ulmk_board_cpu_endinit_clear", "ulmk_board_cpu_endinit_set",
                 "ulmk_kern_main", "ulmk_arch_tick_init", "ulmk_kern_irq_bind_hw",
                 "ulmk_kern_ep_call_timeout", "ulmk_kern_ep_recv", "ulmk_kern_ep_reply"):
        addr, kind = nm[name]
        require(kind == "T" and nm["_ulmk_kernel_exec_start"][0] <= addr
                < nm["_ulmk_kernel_exec_end"][0], f"missing CPU2 supervisor hook: {name}")
    for name in ("ulmk_root_thread", "bridge", "echo_service", "amp_recv", "amp_send"):
        require(nm["_ulmk_user_text_start"][0] <= nm[name][0]
                < nm["_ulmk_user_text_end"][0], f"not CPU2 userspace: {name}")
    csa = nm["_ulmk_csa_pool_start"][0]
    end = nm["_ulmk_csa_pool_end"][0]
    pool = nm["_ulmk_user_pool_start"][0]
    for name in ("service_ep", "gpsr_eps"):
        require(nm["_ulmk_user_ram_start"][0] <= nm[name][0] < pool,
                f"{name} outside CPU2 userspace data (check LTO section flags)")
    require(0x50008000 <= csa < end <= pool and not csa % 64 and end - csa == 8192,
            "bad global DSPR2 CSA pool")
    require(nm["_ulmk_user_pool_end"][0] == 0x50018000 and pool <= 0x50014000,
            "CPU2 needs 16 KiB free and must stop before the ring")
    for section in ("kernel", "user"):
        require(nm[f"__ulmk_{section}_data_load"][0] == nm[f"_ulmk_{section}_data_start"][0],
                "the loader must initialize data in place")

    def code(name):
        return subprocess.check_output(["tricore-elf-objdump", "-d", f"--disassemble={name}",
                                        out / "cpu2.elf"], text=True)

    start = code("_start")
    require("$core_id" in start and "%d0,2," in start and "%d1,%d1,28,3" in start,
            "expected CPU2 guard and linker-derived CSA segment")
    irq = code("_arch_generic_preempt_isr")
    require("$core_id" not in irq and "%d15,0" in irq, "IRQ must use logical slot zero")
    tick = code("ulmk_arch_tick_init")
    require("f0000130" in tick and "f0038498" in tick and ",4098" in tick,
            "expected STM1 CMP0 / SR0, TOS=2, SRPN=2")
    require("<__wrap_ulmk_board_init>" in code("ulmk_kern_start") and
            "<ulmk_board_cpu_wdt_disable_self>" in code("__wrap_ulmk_board_init"),
            "missing local watchdog initialization")
    print(f"CPU2 UP: {nm['_ulmk_user_text_end'][0] - 0xc0000000} B PSPR2, "
          f"CSA {csa:#x}..{end:#x}, {0x50018000 - pool} B pool, STM1 -> CPU2")
