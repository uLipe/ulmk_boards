# First boot: make a light blink

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/getting-started/index.md)

Use `board_blinky` to separate three questions: did the image link, did
the processor start, and does a timed action repeat? A successful flash
only answers whether the programmer could write the image.

## Prepare one bench

Place `ulmk`, `ulmk_boards` and `ulmk_userspace_drivers` side by side.
Add `ulmk_apps` for the
later graphics and silicon examples. Run the Bash examples from **`ulmk/`**.
Python 3 and Docker build the image in the sibling `build/` directory.
Flash and capture run on the host. Prepare **one** setup in the same shell.

### TC275 Lite

Follow the [kit guide](../../../tc275_lite/README.md) for iLLD, the patched
OpenOCD and TAS. Identify the kit's USB serial port; replace the example.
Reserve the kit and close other clients first. The capture script refuses
a busy OpenOCD session or UART. A zero-byte capture is a failure.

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
monitors. The capture script flashes the image itself.

```bash
"$CAP" "$ELF" "$EXPECT" 5
```

On TC275 capture starts after flash and start; check both LEDs alternate.
On Linum the script waits five seconds before reading console memory;
watch green LD1. A banner alone does not prove periodic wakeups.

## If nothing moves

Separate a failed write from an empty capture. Check power and probe
selection first. After a successful write, verify the console transport
and reset with a monitor already attached if a one-shot banner was missed.
On Linum use the matching ELF with symbols, not a serial terminal.

Next: [Send a frame and check the reply](../user-guide/index.md).
