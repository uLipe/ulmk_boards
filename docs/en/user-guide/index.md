# Add a peripheral: send a frame and check the reply

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/user-guide/index.md)

Keep the shell from [first boot](../getting-started/index.md). The timer
and console already work. Now change only the root component and look for
data coming back from a CAN controller. Run the command for **your kit
only**. Each capture programs the target again.

## TC275: compare the bytes

The [demo](../../../tc275_lite/components/board_can_loopback/src/root_thread.c)
uses internal loopback at 500 kbit/s. Every 200 ms it sends identifier
`0x321` and eight bytes. The first four encode a little-endian counter;
the last four stay `CA FE BA BE`.

```bash
build_demo board_can_loopback && "$CAP" "$ELF" 'rx id=0x321' 15
```

![TC275 console capture: successive CAN transmit and receive lines show the same frame identifier and payload](../../assets/animations/board-console.gif)

[Transcript](../../assets/animations/board-console.txt) · Recorded excerpt with edited pauses.

Compare each `tx` with its `rx`, then check that the next pair advances.
The expression only checks the received identifier. This experiment does
not validate a cable, termination or another node on an external bus.

## Linum: connect two controllers

Despite its name, [this demo](../../../witte_linum/components/board_can_loopback/src/root_thread.c)
uses two controllers: `/dev/can0` transmits and `/dev/can1` receives.
The [DTS](../../../witte_linum/dts/board.dts) selects external operation. Connect FDCAN1
and FDCAN2 through a suitable, terminated 500 kbit/s test bus, isolated
from live equipment. Expect `tx id=123` followed by `rx id=123`.

```bash
build_demo board_can_loopback && "$CAP" "$ELF" 'rx id=123' 5
```

No bus available? Read the on-board flash identification instead. `TC OK`
indicates transfer completion, not a recognized manufacturer.

```bash
build_demo board_qspi_jedec && "$CAP" "$ELF" 'QSPI: PASS' 5
```

## Add the operation to your own root

1. Start with the selected board's `board_blinky` component. Keep one
   `ROOT_THREAD` registration like [this one](../../../tc275_lite/components/board_can_loopback/CMakeLists.txt).
   Enabling both demos would give the image two entry points.
2. Add `REQUIRES ulmk_userspace_drivers` and set the image profile.
   On TC275, `set_property(GLOBAL PROPERTY ULMK_DEVICES_board_can_loopback can0)`
   selects `can0` under `/ulmk-devices` in the [DTS](../../../tc275_lite/dts/board.dts).
   Replace `board_can_loopback` with your component name.
3. Check `ulmk_device_manager_init(info)` once in `ulmk_root_thread`.
   Each client opens its own `ulmk_dev_t` with `ulmk_device_open("/dev/can0", &dev)`.
   For PURE this lookup uses the static registry without IPC. Check for
   `ULMK_OK` before using `<ulmk/can.h>` to call the server directly.
4. Send, check the return value, receive and compare the payload. Report
   errors via `board_console_*`. Use `board_timer_sleep_us()` between
   iterations. If receive blocks, the next sleep cannot be the cause.

## Move a client to another board

Compare the profiles. Both boards use `compatible = "ulmk,can"`, but the
[Linum profile](../../../witte_linum/components/board_can_loopback/CMakeLists.txt)
selects `can0 can1` instead of the single instance in the
[TC275 demo](../../../tc275_lite/components/README.md). Keep the controller
configuration in the BSP and the wire format in the client.

On **Linum only**, try these `ulmk_apps` roots in separate images. The
first opens `/dev/screen0`; the second needs only `/dev/input0` and its dependencies.

```bash
build_demo display_hello && "$CAP" "$ELF" 'display_hello: PASS' 10
build_demo display_touch && "$CAP" "$ELF" 'press' 15
```

Look for a blue frame first. In the second run touch the panel during the
capture. `display_touch: ready` is a startup marker; only `press`
shows an input event.

Next: [Implement a driver call](../developer-guide/index.md).
