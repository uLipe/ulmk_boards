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

## Board inputs and controller contracts

| Target | Clocks, IRQs and boot | Memory and resources | Timer |
|---|---|---|---|
| TC275 | [Definitions](../../../tc275_lite/board_config.h), [startup](../../../tc275_lite/board_init.c), [silent printk](../../../tc275_lite/board_printk_stub.c) | [DTS](../../../tc275_lite/dts/board.dts), [linker input](../../../tc275_lite/memory.ld), [boot header](../../../tc275_lite/bmhd.ld.in) | [STM0](../../../tc275_lite/board_timer.c) |
| Linum | [Definitions](../../../witte_linum/board_config.h), [startup and probes](../../../witte_linum/board_init.c), [RTT printk](../../../witte_linum/board_printk.c) | [Base tree](../../../witte_linum/dts/zephyr.dts), [DTS](../../../witte_linum/dts/board.dts), [linker input](../../../witte_linum/memory.ld) | [SysTick and TIM2](../../../witte_linum/board_timer.c) |

- [TC275](../../../tc275_lite/deps/README.md): prefer compatible iLLD functions,
  then Std or inline helpers, then IFX definitions. Check for privileged
  `mfcr` and EndInit dependencies before calling from userspace.
- [Linum](../../../witte_linum/deps/README.md): prefer Cube LL. Reject HAL
  operations that own SysTick, block internally or need unavailable callbacks.
  For manual access record the operation, context, rejected API, reason,
  replacement and test. No initialized globals before runtime initialization.

### Verify each port

The links below locate hardware operations. Clients, codecs and servers of
PURE classes live in `ulmk_userspace_drivers/classes/`. The BSP selects
[bindings and internal services](../../../common/drivers.cmake).

| Class or service | TC275 Lite | Witte Linum | Check |
|---|---|---|---|
| ADC | [adc](../../../tc275_lite/drivers/adc/src/hardware.c) | [adc](../../../witte_linum/drivers/adc/src/hardware.c) | `board_adc_pot`, `board_adc_scan`, `bindings-linum` |
| CAN | [can](../../../tc275_lite/drivers/can/src/hardware.c) | [can](../../../witte_linum/drivers/can/src/hardware.c) | `tc275_transfers`, `linum_native` |
| GPIO | [gpio](../../../tc275_lite/drivers/gpio/src/hardware.c) | [gpio](../../../witte_linum/drivers/gpio/src/hardware.c) | `bindings-tc`, `bindings-linum` |
| I²C | [i2c](../../../tc275_lite/drivers/i2c/src/hardware.c) | [i2c](../../../witte_linum/drivers/i2c/src/hardware.c) | `ipc_codecs`, `portable` |
| INPUT | [button](../../../tc275_lite/drivers/button/src/hardware.c) | [touch](../../../witte_linum/drivers/touch/src/hardware.c) | `gpio_led_notify`, `board_touch_xy` |
| PWM | [pwm](../../../tc275_lite/drivers/pwm/src/hardware.c) | [pwm](../../../witte_linum/drivers/pwm/src/hardware.c) | `board_pwm_led`, `board_pwm_buzzer` |
| SCREEN | — | [display](../../../witte_linum/drivers/display/src/hardware.c) | `display_hello`, `display_touch`, `lvgl_benchmark` |
| SPI | — | — | `tests/conformance/spi` (2 CS) |
| CUSTOM | — | [qspi](../../../witte_linum/drivers/qspi/src/hardware.c) | `board_qspi_jedec`, `linum_transfers` |
| Pinmux | [pinmux](../../../tc275_lite/drivers/pinmux/src/hardware.c) | [pinmux](../../../witte_linum/drivers/pinmux/src/hardware.c) | `driver_unit`, `linum_native` |
| DMA | — | [dma](../../../witte_linum/drivers/dma/src/hardware.c) | `linum_transfers` |
| GPSR | [gpsr](../../../tc275_lite/drivers/gpsr/src/_hardware.h) | — | `drivers/gpsr/tests`, AMP |

A dash means no physical driver of that kind. Both targets compile all nine
classes in the full driver build. SPI uses a simulated controller with two
devices; the QUADSPI flash is not a general SPI bus. Pinmux, DMA and GPSR
use `services/` without public paths. From `ulmk_boards/` on the host run
`bash tests/run-docker.sh` for the containerized BSP suites. With `ulmk_apps`
and vendor dependencies available, from `ulmk_userspace_drivers/` inside
the container run `make -C tests/profiles gen_config run examples` to check
images and SDK consumers. These checks do not replace HIL.

### ADC and DMA

The [Linum profile](../../../witte_linum/components/board_adc_scan/CMakeLists.txt)
selects `adc0`. [Startup](../../../witte_linum/drivers/adc/src/server.c) and
the [IRQ helper](../../../witte_linum/drivers/common/_startup.h) use ADC1
at `0x40022000` (size `0x400`, resource 6), NVIC 18 → slot 14, bit 0.
The [DMA server](../../../witte_linum/drivers/dma/src/server.c) owns DMA1
and DMAMUX1 (IDs 13 and 14); ADC1 request 9 uses stream 0, NVIC 11 → slot 15.
Compare [TC275 startup](../../../tc275_lite/drivers/adc/src/server.c):
VADC G0 SR0, readiness through channel configuration, no DMA dependency.

### PWM and I²C

The TC275 PWM backend uses a fixed clock, defaults to 1 kHz for zero
frequency and clamps duty above 1000. Linum supports a prescaler and rejects
those inputs. Test independent channels, rounding and 0/100% duty.

Both I²C controllers return status in word 0 and data starting in word 2.
The per-phase limit is 8 bytes on TC275 and 16 on Linum. The legacy TC275
API computes the byte count on the client. `ulmk_i2c_write_read` keeps
the bus through repeated START and read; legacy `i2c_writeread` makes two
calls on TC275 and inserts STOP between phases on Linum. Test length limits,
NACK, arbitration loss and recovery. On Linum the DMA client splits 16 bytes
into LOAD messages of 12 and 4 bytes.

### Linum QUADSPI

[Profile](../../../witte_linum/components/board_qspi_jedec/CMakeLists.txt) ·
[root](../../../witte_linum/components/board_qspi_jedec/src/root_thread.c) ·
[commands](../../../witte_linum/drivers/qspi/include/qspi.h) ·
[codec](../../../witte_linum/drivers/qspi/src/qspi_internal.h) ·
[server](../../../witte_linum/drivers/qspi/src/server.c) ·
[compatibility client](../../../witte_linum/drivers/qspi/src/client.c).

Indirect mode: `QSPI` at `0x52005000`, size `0x1000`, ID 19; not the NOR
address range. HCLK 240 MHz divided by 16 (`PRESCALER=15`); PG6, PF8–9 AF10,
PF6–7 and PF10 AF9. NVIC 92 → slot 5, bit 0. CubeH7 has no dedicated
QUADSPI LL and even `HAL_QSPI_Command_IT` polls BUSY with `HAL_GetTick`.
The backend uses CMSIS Device fields.

| `ioctl` | Input and output (32-bit words) |
|---|---|
| `QSPI_IOCTL_JEDEC` (`0x4100`) | No input; 0 signed status, 1 three ID bytes (first in bits 7:0) on success, 2 `SR`, 3 `CR` |
| `QSPI_IOCTL_CMD_READ` (`0x4101`) | 0 command byte, 1 length (1–16 bytes); reply 0 status, data from 1, low byte first |
| `QSPI_IOCTL_READ` (`0x4102`) | Same, with flash offset instead of command; range must fit; `0x0B`, 24-bit address, eight dummy cycles |
| `QSPI_IOCTL_CMD_READ_DBG` (`0x4103`) | Six-word reply: success `SR` in 0, data in 1–4; failure negative status in 0, `SR` in 1; `CR` in 5 |

These are wire positions. `ulmk_ioctl` copies at most five words, so use
`qspi_cmd_read_dbg` and `qspi_last_cr()` for the sixth word. The compatibility
client copies bytes only on success. Invalid arguments
return `ULMK_EINVAL`, unknown commands `ULMK_ENOTSUP`. For `0x9F` the
backend first issues `FF 66 99 AB` (exit QPI, enable reset, reset, release
power-down), sleeping 2 ms after each of the last two commands. Each transfer
clears stale events, writes `DLR` (length minus one for data), `CCR` and
optionally `AR`. The IRQ wait is 100 ms **per transfer**, not per request.
Require `TCF`, no `TEF` and exactly the requested FIFO count. Drain byte by
byte, clear flags through `FCR`, execute `DSB` and acknowledge. Recovery
discards pending notification, waits up to 10 ms for abort if needed and
drains residual bytes. Check [transfer tests](../../../tests/linum_transfers/Makefile)
for short FIFO, timeout, abort and recovery.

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
