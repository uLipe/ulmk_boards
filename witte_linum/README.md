# Witte Linum: from a blinking LED to a working display

[![Leia esta documentação em Português (Brasil)](../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

The Witte Technology Linum runs one Cortex-M7 at 480 MHz. Start with
green LD1 and a console you can read through the debugger. Before trying
graphics, check that the root thread actually received external memory.

## Prepare the bench

Keep `ulmk`, `ulmk_boards` and `ulmk_userspace_drivers` side by side.
Add `ulmk_apps` for graphics
and silicon cases. Use Python 3 and Docker for the build. These are bench
instructions; physical validation of the migration is pending.
On the host, connect [J-Link over SWD](jlink/README.md)
and install SEGGER tools plus `arm-none-eabi-objcopy` and `arm-none-eabi-nm`.
The console is **RTT channel 0**, not USART1. Review the
[dependency setup](deps/README.md) before fetching the headers and RTT.

Run these Bash commands in **`ulmk/`**:

```bash
BOARD=../ulmk_boards/witte_linum
ELF=../build/ulipe-arm-witte_linum/ulmk
CAP=$BOARD/scripts/hil-rtt-capture.sh
"$BOARD/deps/fetch.sh"
```

## Build and observe the first image

```bash
build_linum() {
    python3 tools/dev.py build --board "$BOARD" --clean --no-components \
        --component "$1"
}
build_linum board_blinky
```

Stop if the build failed. The next command **replaces the firmware** at
`0x08000000`, verifies it, starts the target and captures the console.
Confirm the probe and save anything you need before proceeding.

```bash
"$CAP" "$ELF" 'Witte-Linum blinky' 3
```

Expect `status LED = green LD1 (GPIOG2), 100 ms` and a light changing
state every 100 ms. The final argument is a **settling time**: the
capture script resets the CPU, runs it for
three seconds, then reads the RTT buffer. It does not wait for a match
on a live stream. For standalone programming use `flash.sh`
instead of capture; J-Link is the default, `ULMK_PROBE=stlink` selects OpenOCD.

## Prove the memory path before drawing

```bash
build_linum board_sdram_smoke && "$CAP" "$ELF" 'SDRAM: PASS' 3
```

Startup initializes the external memory controller and
checks two words at `0xC0000000`. Only a successful probe publishes the
8 MiB bank. The smoke component
distinguishes three failures:

| RTT suffix after `SDRAM: FAIL` | Check first |
|---|---|
| `(early probe)` | Probe marker and descriptor kind, base and size |
| `(mmap)` | Shared mapping capability, size and returned address |
| `(probe)` | Readiness check after mapping |

`SDRAM: PASS` is a startup check, not a full memory test. With the panel
attached, try the graphics examples from `ulmk_apps` separately:

```bash
build_linum display_hello && "$CAP" "$ELF" 'display_hello: PASS' 5
build_linum display_touch && "$CAP" "$ELF" 'press' 10
```

The first opens `/dev/screen0` for a blue frame. The second opens
`/dev/input0` without the display or backlight; touch and release
the panel to see `press` and `release`. For the LVGL
9.5 DIRECT dual-buffer benchmark, initialize the **apps** submodule:

```bash
git -C ../ulmk_apps submodule update --init deps/lvgl
build_linum lvgl_benchmark && "$CAP" "$ELF" 'lvgl benchmark' 5
```

This checks startup only. Use a live RTT client to follow the scenes
through `lvgl bench DONE scenes=`.

## Check a single peripheral

Rebuild for every row: `build_linum NAME` replaces the same ELF. Check
the physical effect as well as the log; a PWM banner alone is not proof
of a waveform.

| Component | Evidence |
|---|---|
| `board_adc_scan` | `ch0=` through `ch9=` every 500 ms |
| `board_pwm_backlight` | `PWM backlight` and a brightness ramp at 1 kHz carrier |
| `board_pwm_buzzer` | `PWM buzzer` and a 2 kHz tone alternating on/off every 250 ms |
| `board_can_loopback` | `tx id=123` then `rx id=123` on a [connected test bus](../docs/en/user-guide/index.md) |
| `board_qspi_jedec` | `QSPI JEDEC:` and `QSPI: PASS`; `TC OK` alone means an unrecognized ID |
| `board_touch_xy` | `waiting for touch...`, then `touch x=` on contact |

```bash
build_linum board_qspi_jedec && "$CAP" "$ELF" 'QSPI: PASS' 5
build_linum board_touch_xy && "$CAP" "$ELF" 'touch x=' 10
```

## Run a silicon case or recover the console

The silicon wrappers use RTT and the matching `ulmk_apps`
component. This is a single-core target; do not pass `--enable-smp`.

```bash
build_linum silicon_e2e && "$BOARD/scripts/hil-silicon-e2e.sh" "$ELF"
build_linum silicon_device_manager &&
    "$BOARD/scripts/hil-silicon-device-manager.sh" "$ELF"
```

`silicon_device_manager` exercises the optional generic protocol with simulated servers,
not the panel drivers. Use the graphics examples to check real hardware.

If LD1 blinks but RTT is empty, stop other probe clients, check the
`_SEGGER_RTT` symbol against the flashed image and retry the short
`board_blinky` capture. If the board no longer starts, use the
[debug and recovery guide](jlink/README.md).

Next: [Drivers, wiring and memory](drivers/README.md) · [All boards](../README.md).

## Reference

- [`scripts/hil-rtt-capture.sh`](scripts/hil-rtt-capture.sh) — capture script
- [`scripts/flash.sh`](scripts/flash.sh) — flash.sh
- [`board_init.c`](board_init.c) — Startup
- [`components/board_sdram_smoke/src/root_thread.c`](components/board_sdram_smoke/src/root_thread.c) — smoke component
- [`board_sdram.c`](board_sdram.c) — Readiness check
- [`components`](components/) — Component
- [`scripts`](scripts/) — silicon wrappers
