# First boot: make a light blink

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/getting-started/index.md)

Use `board_blinky` to separate three questions: did the image link, did
the processor start, and does a timed action repeat? A successful flash
only answers whether the programmer could write the image.

## Prepare one bench

Place compatible `ulmk`, `ulmk_apps` and `ulmk_boards` checkouts side by
side. Run the Bash examples from **`ulmk/`**. The sibling `build/` directory
holds the output. Use Python 3 and Docker for TC275 or Linum; the P4 uses
native CMake, Ninja and the Espressif tools. Flash and capture run on the
host. Prepare **one** of the following setups in the same shell.

### TC275 Lite

Follow the [kit guide](../../../tc275_lite/README.md) for iLLD, the patched
OpenOCD and TAS. Identify the kit's USB serial port; replace the example.
Use a dedicated session: the capture helper stops OpenOCD processes and
processes holding that serial port.

```bash
BOARD=../ulmk_boards/tc275_lite
ELF=../build/ulipe-tricore-tc275_lite/ulmk
CAP=$BOARD/scripts/hil-serial-capture.sh
export ULMK_HIL_SERIAL=/dev/ttyUSB1
EXPECT='TC275 Lite blinky|Type help'
```

### Witte Linum

Connect a [J-Link over SWD](../../../witte_linum/jlink/README.md). Install the
host Arm binary utilities and J-Link tools. Review the [dependency
destinations](../../../witte_linum/deps/README.md) before fetching.

```bash
BOARD=../ulmk_boards/witte_linum
ELF=../build/ulipe-arm-witte_linum/ulmk
CAP=$BOARD/scripts/hil-rtt-capture.sh
EXPECT='Witte-Linum blinky'
"$BOARD/deps/fetch.sh"
```

### ESP32-P4 Function EV

Use the [UART bridge](../../../esp32p4_ev_function/README.md) and adjust the
ESP-IDF path and port. Check the GPIO26 jumper before expecting visible light.

```bash
BOARD=../ulmk_boards/esp32p4_ev_function
ELF=../build/ulipe-riscv-esp32p4_ev_function/ulmk
CAP=$BOARD/scripts/hil-serial-capture.sh
export IDF_PATH="$HOME/esp/esp-idf"
export ESP_IDF_PATH="$IDF_PATH"
source "$IDF_PATH/export.sh"
export ULMK_HIL_SERIAL=/dev/ttyUSB1
export ULMK_HIL_CONSOLE="$ULMK_HIL_SERIAL"
EXPECT='blinky LED off'
```

## Build before writing anything

```bash
build_demo() {
    python3 tools/dev.py build --board "$BOARD" --clean --no-components \
        --component "$1"
}
build_demo board_blinky
```

`--no-components` ignores saved selections; `--component` selects one root
and pulls in its declared dependencies. `--clean` replaces the board's
build directory. Check that the build succeeded and the output matches
`$ELF`. Keep this shell for the next chapter.

## Flash and observe

The following command **replaces firmware** on the attached target. Check
the probe, board and port, save any firmware you need, and close other
monitors. The P4 script also writes the bootloader and partition table.
The capture script flashes the image itself.

```bash
"$CAP" "$ELF" "$EXPECT" 5
```

The serial kits listen for up to five seconds after flashing. The Linum
instead runs for five seconds before a snapshot of console memory. Look
for alternating LEDs on TC275, green LD1 on Linum or alternating
`blinky LED on` / `off` messages on P4. A single banner is evidence of
startup, not of periodic wakeups.

## If nothing moves

Separate a failed write from an empty capture. Check power and probe
selection first. After a successful write, verify the console transport
and reset with a monitor already attached if a one-shot banner was missed.
On Linum use the matching ELF with symbols, not a serial terminal.
On P4, repeating messages without light point first to the pin assignment.

Next: [Send a frame and check the reply](../user-guide/index.md).
