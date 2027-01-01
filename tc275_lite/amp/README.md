# TC275 Lite AMP port

[![Leia esta documentação em Português (Brasil)](../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

[Lite Kit](../README.md) · [Silicon checks](../scripts/README.md)

This directory supplies hardware support for cold-starting CPU2 outside
the host scheduler. The build project, applications, benchmarks and image
checks live in `ulmk_assymetric/tests/tc275/`. Mount `ulmk_userspace_drivers`
for the shared GPSR service and console dependencies. For the container mounts,
build commands and UART checks, see `ulmk_assymetric/docs/tc275.md`.
Flash **only** `build/tc275/<profile>/host.elf`; it embeds the CPU2 image.

## Boot and resources

- `amp.cmake` configures the topology for a
  `bare` or `ulmk` peer. `board.cmake`, `resources.dtsi`
  and the host linker fragment describe the host.
- During the resource probe, `board_init.c` calls the
  strong `tc275_amp_start` hook in `boot.c` before root creation.
  It checks CPU2 and the interrupt sources, initializes scratchpad ECC,
  loads the embedded ELF, routes the interrupts and starts CPU2.
- `transport.c` and `tc275_amp.h` connect the
  shared DSPR2 ring to GPSR: GPSR21
  signals CPU2 and GPSR01 signals CPU0. `clock.c` uses STM2
  for timing, not for message interrupts.

## Independent CPU2 kernel

`DUAL-UP` runs the minimal echo through the application proxy. `DUAL-BENCH`
measures IPC, direct echo and RPC without that proxy. CPU1 stays parked:
CPU0 uses STM0 and CPU2 needs STM1 for its own tick. Only the bare-metal
profiles (`UP`, `SMP2`) stream PCM.

![DUAL-UP: CPU0 publishes in DSPR2, signals CPU2 via GPSR21 and receives a GPSR01 notification](../../docs/assets/diagrams/dual.en.png)

[Draw.io source](../../docs/assets/diagrams/dual.en.drawio)

`remote/board.cmake` selects physical CPU2 as logical CPU0. The configuration,
inventory and linker map reserve PSPR2 for code and global DSPR2
at `0x50008000` for private data and CSAs. `local_init.c`
defines a strong `ulmk_board_init` that disables only the local watchdog.
Both images compile `board_cpu.c` for local watchdog and
EndInit operations. Neither boot path needs linker wrapping or object extraction.

## Reference

- [`amp.cmake`](amp.cmake)
- [`topology.dts.in`](topology.dts.in) — the topology
- [`board.cmake`](board.cmake)
- [`resources.dtsi`](resources.dtsi)
- [`kernel_text.ld.in`](kernel_text.ld.in) — the host linker fragment
- [`board_init.c`](../board_init.c)
- [`boot.c`](boot.c)
- [`transport.c`](transport.c)
- [`tc275_amp.h`](tc275_amp.h)
- [`drivers/gpsr/include/gpsr.h`](../drivers/gpsr/include/gpsr.h) — GPSR
- [`clock.c`](clock.c)
- [`remote/board.cmake`](remote/board.cmake)
- [`remote/board_config.h`](remote/board_config.h) — configuration
- [`remote/dts/board.dts`](remote/dts/board.dts) — inventory
- [`remote/memory.ld`](remote/memory.ld) — linker map
- [`remote/local_init.c`](remote/local_init.c) — local_init.c
- [`board_cpu.c`](../board_cpu.c)
