# Board command and source reference

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/reference/index.md)

Paths in commands start at `ulmk/`. Links here point to files in
`ulmk_boards`. Each row selects one physical target, not a simulator.

## Build inputs and outputs

| `BOARD` | `ELF` | Build environment |
|---|---|---|
| `../ulmk_boards/tc275_lite` | `../build/ulipe-tricore-tc275_lite/ulmk` | [TriCore, container](../../../tc275_lite/board.cmake) |
| `../ulmk_boards/witte_linum` | `../build/ulipe-arm-witte_linum/ulmk` | [Arm, container](../../../witte_linum/board.cmake) |
| `../ulmk_boards/esp32p4_ev_function` | `../build/ulipe-riscv-esp32p4_ev_function/ulmk` | [RISC-V, host with ESP-IDF](../../../esp32p4_ev_function/board.cmake) |

| `python3 tools/dev.py build` option | Effect |
|---|---|
| `--board "$BOARD"` | Selects the directory passed to CMake as `ULMK_CHIP_DIR` |
| `--clean` | Recreates this board's build directory, including its previous ELF |
| `--no-components` | Ignores `.ulmk/components.conf` |
| `--component NAME` | Adds a component and its dependencies; choose only one `ROOT_THREAD` |
| `--enable-smp` | Enables shared-kernel multicore execution on TC275 or P4; distinct from separate TC275 images |

## Programming and capture

`"$BOARD/scripts/flash.sh" "$ELF"` programs and starts the target.
For hardware-in-the-loop (HIL) checks, use **instead** the capture script
with `"$ELF" 'pattern' seconds`. It programs the target by default.

| Kit | Capture | Host settings |
|---|---|---|
| [TC275](../../../tc275_lite/README.md) | [Serial timeout](../../../tc275_lite/scripts/hil-serial-capture.sh) | `ULMK_HIL_SERIAL`, `ULMK_HIL_SERIAL_BAUD=115200`, TAS and patched OpenOCD |
| [Linum](../../../witte_linum/README.md) | [RTT snapshot after settling](../../../witte_linum/scripts/hil-rtt-capture.sh) | J-Link, `ULMK_NM`, `ULMK_OBJCOPY`; ST-Link for standalone flash/debug only |
| [P4](../../../esp32p4_ev_function/README.md) | [Serial timeout](../../../esp32p4_ev_function/scripts/hil-serial-capture.sh) | `ULMK_HIL_SERIAL`, `ULMK_HIL_CONSOLE`, `ULMK_HIL_BAUD=115200`, `ULMK_HIL_FLASH_BAUD=460800` |

Run one capture at a time. A named `hil-silicon-*.sh` wrapper needs the
ELF of its matching `silicon_*` application. For example, after setting
the [board variables](../getting-started/index.md):

```bash
python3 tools/dev.py build --board "$BOARD" --clean --no-components \
    --component silicon_e2e &&
    "$BOARD/scripts/hil-silicon-e2e.sh" "$ELF"
```

Expected: `SILICON_E2E: PASS`. Rebuild even if the next wrapper uses the
same file name. The [TC275 regression runner](../../../tc275_lite/scripts/hil-silicon-regression.sh)
manages its own builds.

## Locate a service

| Kit | Console | Registration | Hardware examples |
|---|---|---|---|
| TC275 | [ASCLIN0](../../../tc275_lite/board_console.c) | [CAN, PWM, ADC, GPIO](../../../tc275_lite/board_devices.c) | [Components](../../../tc275_lite/components/README.md) |
| Linum | [RTT channel 0](../../../witte_linum/board_console.c) | [Display and input](../../../witte_linum/board_devices.c) | [Drivers and pinout](../../../witte_linum/drivers/README.md) |
| P4 | [UART0 service](../../../esp32p4_ev_function/board_services.c) | [Display and input](../../../esp32p4_ev_function/board_devices.c) | [Drivers and buses](../../../esp32p4_ev_function/drivers/README.md) |

`/dev/disp0` and `/dev/input0` are device-manager names in firmware,
not host files. `display_hello`, `display_touch`, `lvgl_benchmark` and
the `silicon_*` applications come from `ulmk_apps`. The LVGL benchmark
uses its `deps/lvgl` submodule.

Next: [Choose a kit](../../../README.md) or [repeat the loopback experiment](../user-guide/index.md).

## Terms and maintenance

In the sibling kernel checkout, see `ulmk/docs/en/glossary/index.md` for
shared terms and `ulmk/docs/en/editorial/index.md` for instructions on
checking both languages with `tools/docs.py`.
