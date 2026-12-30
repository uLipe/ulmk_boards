# Board command and source reference

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/reference/index.md)

Paths in commands start at `ulmk/`. Links here point to files in
`ulmk_boards`. Each row selects one physical target, not a simulator.

## Build inputs and outputs

| `BOARD` | `ELF` | Build environment |
|---|---|---|
| `../ulmk_boards/tc275_lite` | `../build/ulipe-tricore-tc275_lite/ulmk` | [TriCore, container](../../../tc275_lite/board.cmake) |
| `../ulmk_boards/witte_linum` | `../build/ulipe-arm-witte_linum/ulmk` | [Arm, container](../../../witte_linum/board.cmake) |

| `python3 tools/dev.py build` option | Effect |
|---|---|
| `--board "$BOARD"` | Selects the directory passed to CMake as `ULMK_CHIP_DIR` |
| `--clean` | Recreates this board's build directory, including its previous ELF |
| `--no-components` | Ignores `.ulmk/components.conf` |
| `--component NAME` | Adds a component and its dependencies; choose only one `ROOT_THREAD` |
| `--enable-smp` | Enables shared-kernel multicore execution on TC275; distinct from separate TC275 images |

## Programming and capture

`"$BOARD/scripts/flash.sh" "$ELF"` programs and starts the target.
For hardware-in-the-loop (HIL) checks, use **instead** the capture script
with `"$ELF" 'pattern' seconds`. It programs the target by default.

| Kit | Capture | Host settings |
|---|---|---|
| [TC275](../../../tc275_lite/README.md) | [Serial timeout](../../../tc275_lite/scripts/hil-serial-capture.sh) | `ULMK_HIL_SERIAL`, `ULMK_HIL_SERIAL_BAUD=115200`, TAS and patched OpenOCD |
| [Linum](../../../witte_linum/README.md) | [RTT snapshot after settling](../../../witte_linum/scripts/hil-rtt-capture.sh) | J-Link, `ULMK_NM`, `ULMK_OBJCOPY`; ST-Link for standalone flash/debug only |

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

| Kit | Console | Startup | Native API and examples |
|---|---|---|---|
| TC275 | [ASCLIN0](../../../tc275_lite/board_console.c) | [Services](../../../tc275_lite/board_services.c) | [Drivers](../../../tc275_lite/drivers/README.md) · [Demos](../../../tc275_lite/components/README.md) |
| Linum | [RTT channel 0](../../../witte_linum/board_console.c) | [Services](../../../witte_linum/board_services.c) | [Drivers and pinout](../../../witte_linum/drivers/README.md) |

## Migrate an existing build

- Replace the old `board_devices` adapters with one dependency:
  `REQUIRES ulmk_userspace_drivers`. Keep that sibling next to `ulmk`.
  The default `ULMK_EXTERNAL_COMPONENTS=ulmk_assymetric;ulmk_userspace_drivers`
  permits discovery; the application selects its [device profile](../user-guide/index.md).
  The bare kernel and its driverless SDK do not require that checkout.
  `hello_world`, `ping_pong` and the TC275 AMP tests use shared driver
  sources from that checkout with their own startup and no device registry.
- Rebuild cleanly. `display_hello`, `display_touch`, `lvgl_benchmark`
  and `silicon_*` come from `ulmk_apps`; LVGL uses its `deps/lvgl` submodule.
- The optional generic protocol is for custom servers.
  `silicon_device_manager` supplies simulated echo, display and input servers.
  Even on a kit, this case tests the protocol, not physical drivers.
- ESP32-P4 is retired. For historical reproduction use separate checkouts of
  `ulmk` at `86c5d77`, `ulmk_boards` at `51b7baf` and `ulmk_apps` at `7d19f3c`.
  Boot panicked before the root in UP and SMP. The SPI UP user RAM size
  (21,376 bytes) did not fit one NAPOT PMP region. Recheck the layout and
  protection before any return; these revisions are not a working HIL baseline.

Next: [Choose a kit](../../../README.md) or [repeat the loopback experiment](../user-guide/index.md).

## Terms and maintenance

In the sibling kernel checkout, see `ulmk/docs/en/glossary/index.md` for
shared terms and `ulmk/docs/en/editorial/index.md` for instructions on
checking both languages with `tools/docs.py`.
