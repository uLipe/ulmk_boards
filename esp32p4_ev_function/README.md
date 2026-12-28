# ESP32-P4 Function EV Board: from the console to the panel

[![Leia esta documentação em Português (Brasil)](../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

Start with the serial bridge. You can see the application change the
backlight signal every 100 ms even if the display is not connected. Then
check external memory before asking it to feed the panel.

## Prepare the host and identify the connectors

Keep `ulmk`, `ulmk_boards` and `ulmk_apps` side by side. Run these Bash
commands in **`ulmk/`** on the host. Install CMake, Ninja and an ESP-IDF
environment for ESP32-P4 with `riscv32-esp-elf` (prefer GCC 14 or newer),
esptool and pySerial. Adjust the path and port:

```bash
export IDF_PATH="$HOME/esp/esp-idf"
export ESP_IDF_PATH="$IDF_PATH"
source "$IDF_PATH/export.sh"
BOARD=../ulmk_boards/esp32p4_ev_function
ELF=../build/ulipe-riscv-esp32p4_ev_function/ulmk
CAP=$BOARD/scripts/hil-serial-capture.sh
export ULMK_HIL_SERIAL=/dev/ttyUSB1
export ULMK_HIL_CONSOLE="$ULMK_HIL_SERIAL"
```

| Connection | Use |
|---|---|
| UART bridge, often `/dev/ttyUSB1` | Flash at 460800 baud; read UART0 at 115200 |
| USB Serial/JTAG, `303a:1001` | Built-in debugger, sometimes also `/dev/ttyACM*` |
| USB 2.0 “USB Device” / USB Full-speed | High-speed OTG / full-speed OTG and power, not JTAG |
| J1 GPIO26 / GPIO27 | Custom backlight and LCD reset jumpers. Stock backlight wiring uses GPIO23. |

[board.cmake](board.cmake) requests a native build (`UL_BOARD_HOST_BUILD=1`),
`rv32imafc` / `ilp32f`, a 16 KiB root stack, ESP-IDF SOC/HAL headers
including `register/hw_ver3`, and generated ROM linker includes. It uses
[peripheral symbols](periph_syms.ld) and ROM `PROVIDE` definitions, not
`libidf` or FreeRTOS. Check the IDF tree first if a register header is missing.

## Build and flash one image

```bash
build_p4() {
    local component=$1
    shift
    python3 tools/dev.py build --board "$BOARD" --clean --no-components \
        --component "$component" "$@"
}
build_p4 board_blinky
```

Stop if the build fails. [flash.sh](scripts/flash.sh) uses `elf2image`
with segments, DIO, 80 MHz and 16 MB flash. **It replaces the bootloader
at `0x2000`, partition table at `0x8000` and app at `0x10000`.** Confirm
the target and save any needed firmware first. The [factory partition](scripts/partitions.csv)
is 3 MiB; changing the CSV does not rebuild the [prebuilt images](scripts/prebuilt/).

```bash
"$BOARD/scripts/flash.sh" "$ELF" && "$BOARD/scripts/monitor.sh"
```

Look for `blinky LED on` and `blinky LED off`. The [monitor](scripts/monitor.sh)
uses `ULMK_HIL_SERIAL`. For separate flash and console ports, set
`ULMK_HIL_CONSOLE` for automated capture and monitor that port with
`python3 -m serial.tools.miniterm "$ULMK_HIL_CONSOLE" 115200`.

## Repeat a hardware check

Close the monitor. The [capture script](scripts/hil-serial-capture.sh)
flashes first, clears the input buffer and waits up to the specified
seconds for a Python regular expression. Rebuild before changing demos:

```bash
build_p4 board_spi_loopback && "$CAP" "$ELF" 'SPI: PASS both instances' 15
build_p4 board_can_loopback && "$CAP" "$ELF" 'rx id=0x100 len=8 PASS' 15
```

| Other [components](components/) for `build_p4` | Look for |
|---|---|
| `hello_world` (kernel) | `hello from userspace` |
| `board_blinky` / `board_pwm_backlight` | `blinky LED off` / `pwm duty=` |
| `board_adc_scan` | `ch0=` through `ch3=` |
| `board_dma_memcpy` / `board_gdma_axi_memcpy` | `DMA: PASS` / `GDMA_AXI: PASS` |
| `board_pmp_neg` | `PMP_NEG: PASS` for the specific probes, not a general isolation guarantee |

## Bring up the display

[Board services](board_services.c) attempt PSRAM initialization even in
`board_blinky`. Look for `psram tune ok` and `psram axi ok` after reset.
With the panel connected, [device registration](board_devices.c) exposes
`/dev/disp0` and `/dev/input0`. Check the blue frame and `dsi fb stream`,
then touch the panel during the second run. LVGL 9.5 uses the **apps**
submodule and two framebuffers in DIRECT mode.

```bash
build_p4 display_hello && "$CAP" "$ELF" 'display_hello: PASS' 20
build_p4 display_touch && "$CAP" "$ELF" 'press' 20
git -C ../ulmk_apps submodule update --init deps/lvgl
build_p4 lvgl_benchmark && "$CAP" "$ELF" 'lvgl bench DONE scenes=' 220
```

## Enable the second core

Single-core is the default. [CPU startup](board_smp.c) releases CPU1 and
sets its boot address via `ets_set_appcpu_boot_addr`. Soft interrupts use
HP_SYSTEM and the interrupt matrix, not CLINT. Rebuild for each mode:

```bash
build_p4 silicon_smp_smoke --enable-smp &&
    "$BOARD/scripts/hil-silicon-smp-smoke.sh" "$ELF"
build_p4 silicon_e2e --enable-smp &&
    "$BOARD/scripts/hil-silicon-e2e.sh" "$ELF"
build_p4 smp_affinity_console --enable-smp &&
    "$CAP" "$ELF" '(?s)beat on CPU0.*beat on CPU1' 15
```

Expect `SILICON_SMP_SMOKE: PASS`, `SILICON_E2E: PASS` and recurring
[beats from both CPUs](components/smp_affinity_console/src/root_thread.c).
With the same flag, `smp_spi_can` reports SPI2 and ID `0x100`
smoke checks before starting SPI on CPU0 and CAN on CPU1. `smp_display_touch`
registers the display on CPU0 and starts an input reader on CPU1.
The other [silicon wrappers](scripts/) cover `silicon_unit` and
`silicon_device_manager`; pass each its matching ELF.

## Debug and recover

If esptool cannot synchronize, release the serial port, verify the bridge
and retry with `ULMK_HIL_FLASH_BAUD=115200`. If automatic reset fails,
hold BOOT while tapping RESET, release BOOT and retry the flash. Return
to `board_blinky` before debugging the panel. If a one-time line is
missing, reset with a monitor already open.

For debugging use **USB Serial/JTAG**. [openocd-p4.sh](scripts/openocd-p4.sh)
looks for Espressif OpenOCD and the built-in P4 configuration; override
`OPENOCD` with the executable path if needed.

```bash
lsusb -d 303a:1001
"$BOARD/scripts/openocd-p4.sh"
```

In a second ESP-IDF shell in `ulmk/`:

```bash
riscv32-esp-elf-gdb ../build/ulipe-riscv-esp32p4_ev_function/ulmk \
    -ex 'target remote :3333'
```

Next: [Drivers, memory and interrupt routing](drivers/README.md) ·
[All boards](../README.md).
