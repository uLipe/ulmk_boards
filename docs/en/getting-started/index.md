# First boot: make a light blink

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/getting-started/index.md)

Use `board_blinky` to distinguish linking, boot and periodic wakeups. You
can build without a kit. Only the capture command writes firmware.

## Prepare the build without a board

Use Bash, Python 3, Git and Docker on the host. Place `ulmk`, `ulmk_boards`
and `ulmk_userspace_drivers` side by side. Add `ulmk_apps` only for later
graphics and silicon examples. Run commands from **`ulmk/`** in one shell.
The first `tools/dev.py` invocation builds the `ulipe-microkernel:dev`
image if missing; allow network access for this and the vendor downloads.

Choose **one** kit below for blinky. To [write a dual-board application](../user-guide/index.md)
instead, install both sets of dependencies. If needed, run
`python3 tools/dev.py` and type `exit` in the container to prepare the
image before the offline builds. No probe or flash tools are needed yet.

### TC275 Lite

Install [iLLD for TC27D](../../../tc275_lite/deps/README.md) first.
Return to `ulmk/`. Replace the example serial port before capture.

```bash
BOARD=../ulmk_boards/tc275_lite
ELF=../build/ulipe-tricore-tc275_lite/ulmk
CAP=$BOARD/scripts/hil-serial-capture.sh
export ULMK_HIL_SERIAL=/dev/ttyUSB1
EXPECT='TC275 Lite blinky|Type help'
```

### Witte Linum

Review the [CMSIS, LL and RTT destinations](../../../witte_linum/deps/README.md)
before fetching. The console uses RTT channel 0, not USART1.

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
build directory under `../build/`. Check for `ROOT_THREAD: board_blinky`,
exit status zero and the ELF at `$ELF`. Stop on failure: check that the
driver checkout is a sibling and that the vendor headers are in place.
Keep this shell for the next chapter.

## Flash and observe

The following command **replaces firmware** on the attached target. Check
the probe, board and port, save any firmware you need, and close other
monitors. The capture script flashes the image itself. Prepare only the
selected kit:

- **TC275:** follow the [kit guide](../../../tc275_lite/README.md) for
  patched OpenOCD and TAS. Install pySerial, identify the USB UART
  (115200 8N1) and confirm `ULMK_HIL_SERIAL`. A busy UART or OpenOCD
  session stops capture.
- **Linum:** connect [J-Link over SWD](../../../witte_linum/jlink/README.md).
  Install J-Link tools, `arm-none-eabi-objcopy` and `arm-none-eabi-nm`.

```bash
"$CAP" "$ELF" "$EXPECT" 5
```

On TC275 the five-second UART window starts after flash and start. Look
for `TC275 Lite blinky` and both LEDs alternating every 100 ms. On Linum
the script waits five seconds before reading console memory; look for
`Witte-Linum blinky` and green LD1 changing state every 100 ms. A banner
alone does not prove periodic wakeups.

## If nothing moves

Zero bytes is a failure. Separate a failed write from an empty capture. Check power and probe
selection first. After a successful write, verify the console transport
and reset with a monitor already attached if a one-shot banner was missed.
On Linum use the matching ELF with symbols, not a serial terminal.

## Change the application

Keep the same board and change just the component:

```bash
build_demo board_can_loopback
```

Check for `ROOT_THREAD: board_can_loopback`. This replaces `$ELF` on the
host, not the running blinky. Do not reuse its `$EXPECT`. The
[CAN guide](../user-guide/index.md) shows how to write your own client
and how to [capture the supplied demos](../user-guide/index.md#check-the-supplied-demos)
with the right wiring and patterns.
