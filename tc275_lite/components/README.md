# TC275 Lite projects: from a serial command to three cores

[![Leia esta documentação em Português (Brasil)](../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

[All boards](../../README.md) · [First CAN project](../README.md) · [Driver tutorial](../drivers/README.md) · [HIL procedures](../scripts/README.md)

## Change the running example

After the first loopback, try changing `PERIOD_US` in the
CAN root thread from `200000u` to
`500000u`. Rebuild and flash `board_can_loopback` again. The sequence
should advance about twice a second; the bus bit rate stays at 500 kbit/s.
This separates application pacing from controller configuration.

For a different project, set `APP` to **one** name below. Run on the host
from `ulmk` with the [dependencies](../deps/README.md) installed. The
build reuses the same output path. Only run the flash step on a dedicated
kit with [TAS running](../scripts/README-openocd.md): it replaces PFlash
and requires exclusive probe access.

```bash
BOARD=../ulmk_boards/tc275_lite
ELF=../build/ulipe-tricore-tc275_lite/ulmk
APP=board_blinky
python3 tools/dev.py build --board "$BOARD" --clean \
  --no-components --component "$APP" &&
  "$BOARD/scripts/flash.sh" "$ELF"
```

Open the VCOM at 115200 8N1 after release. The same build selection works
for `hello_world` (built in) and `ping_pong` (sibling `ulmk_apps`). Each
provides its own root. To [create a component](../../docs/en/user-guide/index.md)
under `tc275_lite/components/`, register a unique `NAME`, your source path
and `ROOT_THREAD`. `ULMK_CHIP_DIR` makes these
components discoverable. Multi-image tests live in `ulmk_assymetric/tests/tc275/`
and use the [AMP port](../amp/README.md).

## Read the hardware results

| Component | What to do and observe |
|---|---|
| `board_blinky` | LED1/2 alternate every 100 ms. Send `help`, `status`, `led1 on`, `led1 off`, `led2 on` or `led2 off`. Look for `led1=` in the status. |
| `gpio_led_notify` | Press Button1 on P00.7 to swap the LEDs. Despite the name, the app samples `/dev/input0` every 20 ms, sleeping between calls. P00.7 has no ERU input. |
| `board_adc_pot` | Turn the potentiometer on AN0, VADC G0CH0. `pot raw=` changes at about 5 Hz; full scale is 4095 and the voltage estimate uses 3300 mV. |
| `board_pwm_led` | Watch opposite brightness ramps of about 4 s. GTM TOM0 CH12/13 drives active-low P00.5/P00.6 at 1 kHz, duty in thousandths. |
| `board_can_loopback` | Node 0 transmits to node 1, both in LBM. TX P20.8, RX P20.7 and TLE9251 `#NEN` P20.6 low remain configured. `loopback=0` selects the external path and needs a real bus. |
| `board_i2c_scanner` | Use I2C0 at 100 kbit/s: SCL P15.4, SDA P15.5. Provide external pull-ups; a sensor module may already have them. |
| `board_irq_attach_blinky` | UP only. Look for `attach ok` and increasing `heartbeat hits=`. STM1 CMP0 rearms at about 5 Hz; the awakened thread changes the LEDs. |
| `freertos_blinky` and `freertos_sem_demo` | The `freertos` userspace compatibility layer runs tasks on ulmk, not a second RTOS. Check alternating LEDs or `Task A` and `Task B got sem`. |

**Reading the I2C grid:** zero is blank; a hex address means ACK and `--`
means NACK. `TO` marks a timeout, `!!` another error and `..` an untested
address after the scan stopped. Check for `scan incomplete` before interpreting
`found 0 device(s)` as an empty bus. A positive test needs a known slave.

**Choosing an interrupt:** for edges use `ulmk_gpio_subscribe()` on a pin in
the ERU table, e.g. P00.4 (channel 2,
selection 2). GPIO handles EIFR and `SRC_SCUERU0`. The attach example
instead uses a trusted supervisor callback. It only services the timer
and returns `true` for kernel acknowledgment and notification. Never
call LED IPC in that callback. `board.cmake` enables
`ULMK_CONFIG_IRQ_ATTACH` by default; disabling it yields `ENOTSUP`.

## Migrate the four Device Manager demos

Remove the historical `_dm` suffix from saved selections. Each root
requires `ulmk_userspace_drivers` and selects a DTS
profile. Call `ulmk_device_manager_init(info)` once in root. Stop on
failure; do not start a second GPIO server or retry a partial startup.

| Component | Profile, path and header |
|---|---|
| `board_adc_pot` | `adc0` → `/dev/adc0`, `<ulmk/adc.h>` |
| `board_pwm_led` | `pwm0` → `/dev/pwm0`, `<ulmk/pwm.h>` |
| `board_can_loopback` | `can0` → `/dev/can0`, `<ulmk/can.h>` |
| `gpio_led_notify` | `input0` → `/dev/input0` (`<ulmk/input.h>`), `gpio0` → `/dev/gpio0` (`<ulmk/gpio.h>`) |

Each consumer checks `ulmk_device_open(path, &dev)` before using the
[typed IPC client](../drivers/README.md). Opening these PURE devices is
local; only the operations contact the server.

## One kernel on three cores

In the same shell, replace the build step with:

```bash
APP=smp_console_3cpu
python3 tools/dev.py build --board "$BOARD" --clean --enable-smp \
  --no-components --component "$APP" &&
  "$BOARD/scripts/flash.sh" "$ELF"
```

- `smp_console_3cpu`: look for beats
  on **all three** CPUs every 500 ms and no affinity warning.
- `smp_can_demo`: compare `CPU0 TX` with
  `CPU1 decoded seq` and check both LEDs.
- `smp_tps_pwm`: turn the pot. CPU0 and
  CPU1 request samples at 10 Hz from the CPU2 server and drive
  complementary PWM outputs. An ADC error holds the previous duty;
  a zero sample is valid.

In SMP, CPU1 owns STM1 for its tick. Do not combine it with the UP attach
example. For automated captures use the [HIL guide](../scripts/README.md).

## Reference

- [`board_can_loopback/src/root_thread.c`](board_can_loopback/src/root_thread.c) — CAN root thread
- [`board_can_loopback/CMakeLists.txt`](board_can_loopback/CMakeLists.txt) — registration example
- [`board_blinky/src/root_thread.c`](board_blinky/src/root_thread.c) — board_blinky
- [`gpio_led_notify/src/root_thread.c`](gpio_led_notify/src/root_thread.c) — gpio_led_notify
- [`board_adc_pot/src/root_thread.c`](board_adc_pot/src/root_thread.c) — board_adc_pot
- [`board_pwm_led/src/root_thread.c`](board_pwm_led/src/root_thread.c) — board_pwm_led
- [`board_i2c_scanner/src/root_thread.c`](board_i2c_scanner/src/root_thread.c) — board_i2c_scanner
- [`board_irq_attach_blinky/src/root_thread.c`](board_irq_attach_blinky/src/root_thread.c) — board_irq_attach_blinky
- [`freertos_blinky/src/root_thread.c`](freertos_blinky/src/root_thread.c) — freertos_blinky
- [`freertos_sem_demo/src/root_thread.c`](freertos_sem_demo/src/root_thread.c) — freertos_sem_demo
- [`drivers/gpio/src/hardware.c`](../drivers/gpio/src/hardware.c) — ERU table
- [`board.cmake`](../board.cmake)
- [`dts/board.dts`](../dts/board.dts) — DTS
- [`smp_console_3cpu/src/root_thread.c`](smp_console_3cpu/src/root_thread.c) — smp_console_3cpu
- [`smp_can_demo/src/root_thread.c`](smp_can_demo/src/root_thread.c) — smp_can_demo
- [`smp_tps_pwm/src/root_thread.c`](smp_tps_pwm/src/root_thread.c) — smp_tps_pwm
