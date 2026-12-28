# Linum with J-Link: programming, debugging and recovery

[![Leia esta documentação em Português (Brasil)](../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

## Connect and program

Use device `STM32H753ZI`, SWD at 4000 kHz. Check target power, reference
voltage, ground, SWDIO and SWCLK. Connect reset for recovery. Run commands
from `ulmk/` after a [successful build](../README.md). Close any program
already using the probe. Flashing replaces the image at `0x08000000`.

```bash
BOARD=../ulmk_boards/witte_linum
ELF=../build/ulipe-arm-witte_linum/ulmk
ULMK_PROBE=jlink "$BOARD/scripts/flash.sh" "$ELF"
```

[flash.sh](../scripts/flash.sh) converts the ELF to a temporary binary,
loads and verifies it, resets and runs the processor. Expect `flash + start — done`.
Overrides: `ULMK_JLINK`, `ULMK_OBJCOPY`, `ULMK_FLASH_TIMEOUT` (60 s).
Alternatively use `ULMK_PROBE=stlink` with the [OpenOCD configuration](../openocd/witte_linum.cfg).

## Debug and watch the console

Start the [GDB server](../scripts/debug.sh) in that shell:

```bash
ULMK_PROBE=jlink "$BOARD/scripts/debug.sh"
```

In another terminal in `ulmk/`:

```bash
arm-none-eabi-gdb ../build/ulipe-arm-witte_linum/ulmk \
    -ex 'target remote :3333'
```

`ULMK_JLINK_GDB` selects the server executable and `ULMK_GDB_PORT` changes
the port; change the GDB command to match. Run `JLinkRTTClient` in another
terminal for channel 0. Resume the CPU in GDB if it is halted.

## Recover a missing capture

Stop the GDB server and live clients first. The [RTT capture](../scripts/hil-rtt-capture.sh)
requires `JLinkExe` on `PATH`, even when standalone flashing uses another
probe. It finds `_SEGGER_RTT` with `arm-none-eabi-nm`, briefly halts the
target to dump the control block and payload, and matches `grep -E`.
Do not run concurrent captures; the dump paths are shared.

- **Missing symbol:** use the unstripped ELF from the exact build on the board.
- **Missing RTT signature:** verify the CPU reached [console startup](../board_console.c).
  `ULMK_HIL_SKIP_FLASH=1` skips programming, not the capture reset.
- **Empty buffer:** retry with a short settling time and no other reader.
  The finite [RTT buffer](../deps/SEGGER_RTT_Conf.h) can drop output.
- **SWD lost after sleep:** [early setup](../board_init.c) keeps D1 debug
  enabled across low-power states. Check reset wiring, reconnect under
  reset with the probe tools if necessary, then reflash a known `board_blinky`
  image. Do not use a mass erase as a first diagnostic.

Next: [Check external memory and the panel](../README.md).
