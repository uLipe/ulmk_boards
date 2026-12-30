# AURIX TC275 Lite Kit: your first CAN loopback

[![Leia esta documentação em Português (Brasil)](../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

[All boards](../README.md) · [Example projects](components/README.md) · [Driver tutorial](drivers/README.md) · [Hardware checks](scripts/README.md)

Start with `board_can_loopback` on the Infineon `KIT_AURIX_TC275_LITE`
(`SAK-TC275TP-64F200W`). One MultiCAN node sends a frame and another
receives it inside the chip. You only need a USB data cable and the kit.
Leave the external CAN bus disconnected. Each pair of console lines
lets you check the payload even if you missed the startup banner.

On this kit the userspace console sends the boot banner through ASCLIN
before the first application message. The full banner is on by default,
including on AMP hosts with `ULMK_CONFIG_DEBUG_PRINTK=0`. The kernel does
not write to the UART. The banner stays out of the RAM log used for
hardware checks.

## Build one application

1. Keep `ulmk` and `ulmk_boards` side by side. Use Python 3 and Docker on
   the host. The container build needs neither USB nor `ulmk_apps` for
   this native demo. Add `ulmk_apps` for FreeRTOS and silicon tests.
2. [Install the TC27D headers](deps/README.md) once in this board checkout.
3. From the **`ulmk` root** on the host, run:

```bash
BOARD=../ulmk_boards/tc275_lite
ELF=../build/ulipe-tricore-tc275_lite/ulmk
python3 tools/dev.py build --board "$BOARD" --clean \
  --no-components --component board_can_loopback
```

The output is `$ELF`, without an `.elf` suffix. Stop here if you only
want to build. [board.cmake](board.cmake) supplies the BSP, not an
application entry point. The selected [component](components/board_can_loopback/CMakeLists.txt)
provides the only `ROOT_THREAD`. The default image runs on CPU0 (UP).

## Flash and read the echo

**This replaces the application in PFlash.** Use a dedicated Linux x86-64
host session. The flash script refuses an active OpenOCD session.
Connect just this kit, [install the host tools and start TAS](scripts/README-openocd.md)
in a separate terminal. Close any debugger or serial monitor.

Back in the build terminal, identify the kit's USB VCOM (interface 01).
Replace `/dev/ttyUSB1` below with its actual port. Only flash after
confirming the kit and a successful build.

```bash
ls -l /dev/serial/by-id/
udevadm info -q property -n /dev/ttyUSB1
"$BOARD/scripts/flash.sh" "$ELF"
```

Wait for `flash + start — done`. Open that VCOM at **115200 8N1**, for
example with `python3 -m serial.tools.miniterm /dev/ttyUSB1 115200`
if pySerial is installed. Exit miniterm with `Ctrl+]`.

![TC275 serial console showing matching CAN transmit and receive frames](../docs/assets/animations/board-console.gif)

[Transcript](../docs/assets/animations/board-console.txt) · Recorded excerpt with edited pauses.

Look for `tx id=0x321` followed by `rx id=0x321`, both with `dlc=8`.
Compare the eight bytes: the first four encode the sequence number,
least significant byte first; the last four stay `CA FE BA BE`.
Expect about five pairs per second at 500 kbit/s. This checks internal
loopback and the receive path, not external wiring or termination.

If there is no output, check the VCOM and baud rate before debugging CAN.
A transmit line alone does not confirm reception. For errors such as
`can_send failed`, follow the [root thread](components/board_can_loopback/src/root_thread.c)
into the [CAN server](drivers/can/src/server.c). The kit uses a userspace
[console](board_console.c); [kernel printk](board_printk_stub.c) is silent.

## Choose the next task

Following the cross-board tutorials? Continue with [first boot and LED timing](../docs/en/getting-started/index.md),
[automatic CAN capture](../docs/en/user-guide/index.md) or [implementing an IPC driver call](../docs/en/developer-guide/index.md).

| Your goal | Where to start |
|---|---|
| Change the example or use another peripheral | [Components, pin assignments and expected output](components/README.md) |
| Write a client or port an application | [Start a driver and follow IPC](drivers/README.md) · [Native migration](components/README.md#migrate-the-four-device-manager-demos) |
| Maintain the BSP | [Memory, clocks and permissions](drivers/README.md#hardware-reference) · [iLLD integration](deps/README.md) · [Kit manual](https://www.infineon.com/assets/row/public/documents/10/44/infineon-aurix-tc275-lite-kit-usermanual-en.pdf) |
| Investigate boot or debugging | [Host troubleshooting](scripts/README-openocd.md) · [OpenOCD targets](openocd/README.md) · [Patch maintenance](openocd/patches/README.md) |
| Validate an image or compare latencies | [UP/SMP silicon suite, board checks and benchmarks](scripts/README.md) |
| Run on several cores | [One kernel on CPU0/1/2 (SMP)](components/README.md#one-kernel-on-three-cores) · [Independent kernels on CPU0 and CPU2 (AMP)](amp/dual_ulmk/README.md) |
