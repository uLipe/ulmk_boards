#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Check the exact flash image the Lite Kit HIL scripts will program."""
from pathlib import Path
import runpy
import struct
import subprocess
import sys


def require(ok, reason):
    if not ok:
        raise SystemExit(reason)


def symbols(path):
    lines = subprocess.check_output(["tricore-elf-nm", path], text=True)
    return {name: (int(addr, 16), kind) for addr, kind, name in
            (line.split() for line in lines.splitlines() if len(line.split()) == 3)}


def check_gpsr(path, nm, tx, kernel=True):
    def code(name):
        return subprocess.check_output(["tricore-elf-objdump", "-d",
                                        f"--disassemble={name}", path], text=True)

    kick = code("ulmk_board_irq_kick")
    require(tx in kick and ",26,1" in kick and kick.count("dsync") == 2,
            f"{path}: expected ordered SETR to {tx}")
    if not kernel:
        require("<ulmk_board_irq_kick>" in code("cpu2_doorbell"),
                "bare CPU2 must respond via GPSR01")
        return
    addr, kind = nm["ulmk_board_irq_kick"]
    require(kind == "T" and nm["_ulmk_kernel_exec_start"][0] <= addr
            < nm["_ulmk_kernel_exec_end"][0], f"{path}: SETR outside supervisor")
    require("<ulmk_board_irq_kick>" in code("ulmk_syscall_router")
            and "syscall 68" in code("gpsr_server"), f"{path}: missing paired trap")
    for name in ("gpsr_server", "gpsr_init", "gpsr_open", "gpsr_kick"):
        require(nm["_ulmk_user_text_start"][0] <= nm[name][0]
                < nm["_ulmk_user_text_end"][0], f"{path}: {name} outside userspace")


def check_payload(elf, dual=False):
    require(elf[:7] == b"\x7fELF\x01\x01\x01", "expected ELF32 LE")
    kind, machine, version, pc, off = struct.unpack_from("<HHIII", elf, 16)
    require((kind, machine, version, pc) == (2, 44, 1, 0xc0000000), "wrong CPU2 entry")
    require(struct.unpack_from("<HH", elf, 42) == (32, 2), "unexpected program headers")
    ram = 0x50008000 if dual else 0xd0008000
    for base, limit, perms in [(pc, 32768, 5), (ram, 65536, 6)]:
        segment = struct.unpack_from("<8I", elf, off)
        tag, start, vma, lma, size, mem, flags, align = segment
        require((tag, vma, lma, flags) == (1, base, base, perms), "bad CPU2 PT_LOAD")
        require(0 < mem <= limit and size <= mem and start + size <= len(elf)
                and align and (start - base) % align == 0, "bad CPU2 range")
        off += 32


def main():
    require(len(sys.argv) == 2 and sys.argv[1] in ("UP", "SMP2", "DUAL-UP"),
            "usage: verify.py UP|SMP2|DUAL-UP (from the build tree)")
    label = sys.argv[1]
    smp = label == "SMP2"
    dual = label == "DUAL-UP"
    out = Path.cwd()
    host = out / "host.elf"
    payload = (out / "payload.elf").read_bytes()
    check_payload(payload, dual)
    remote = symbols(out / "cpu2.elf")
    check_gpsr(out / "cpu2.elf", remote, "f0039004", dual)
    if dual:
        profile = runpy.run_path("/board/amp/dual_ulmk/verify_dual.py")
        profile["check_remote"](out, remote, require)
    else:
        for name in ["amp_stream_join", "amp_stream_take", "amp_stream_release"]:
            require(0xc0000000 <= remote[name][0] < 0xc0008000, f"missing CPU2 stream path: {name}")
    nm = symbols(host)
    check_gpsr(host, nm, "f0039044")
    require(nm["_start"] == (0xa0000020, "T"), "wrong BMHD target")
    require("_ulmk_cpu2_start" not in nm, "host must not start CPU2 via SMP")
    require(("_ulmk_cpu1_start" in nm) == smp, "unexpected CPU1 startup")
    hooks = ["ulmk_board_wdt_disable_early", "__wrap_ulmk_board_ready_resources",
             "ulmk_board_cpu_start", "amp_elf_load", "ulmk_board_cpu_endinit_clear",
             "gpsr_route_prepare"]
    if smp:
        hooks += ["_ulmk_cpu1_start", "ulmk_kern_secondary_main"]
        sizes = subprocess.check_output(["tricore-elf-nm", "-S", host], text=True)
        arrays = {n: int(size, 16) for _, size, _, n in
                  (l.split() for l in sizes.splitlines() if len(l.split()) == 4)}
        require(arrays.get("g_secondary_armed") == 8, "expected exactly two SMP slots")
    for name in hooks:
        addr, kind = nm[name]
        require(kind == "T" and nm["_ulmk_kernel_exec_start"][0] <= addr
                < nm["_ulmk_kernel_exec_end"][0], f"missing strong supervisor hook: {name}")
    extra = (["dual_boot_wait", "dual_check_ipc"] if dual
             else ["amp_stream_publish", "amp_stream_credits"])
    for name in ["ulmk_root_thread", "driver", "witness", "amp_recv", "amp_submit",
                 "amp_collect", *extra]:
        require(nm["_ulmk_user_text_start"][0] <= nm[name][0]
                < nm["_ulmk_user_text_end"][0], f"not executable by driver: {name}")
    bsp = runpy.run_path("/board/scripts/elf-flash-hex.py")
    base, image = bsp["pack_image"](*bsp["parse_elf"](host))
    require(base == 0x80000000 and len(image) <= 0x20000, "outside gate PFlash budget")
    require(image[:32] == struct.pack("<8I", 0xa0000020, 0xb3590078, 0, 0, 0, 0,
                                      0xbba9d932, 0x445626cd), "BMHD mismatch")
    offset = nm["payload"][0] - 0xa0000000
    require(image[offset:offset + len(payload)] == payload, "missing CPU2 image")
    print(f"TC275 {label} preflight PASS: "
          f"{len(image)} B PFlash, {len(payload)} B CPU2 ELF")


if __name__ == "__main__":
    main()
