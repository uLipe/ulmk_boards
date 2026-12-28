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

## P4: ask the demo to compare

The [TWAI0 self-test](../../../esp32p4_ev_function/components/board_can_loopback/src/root_thread.c)
checks the send result, ID `0x100`, length and eight bytes `1` through `8`
once a second. Match the verdict, since even a failed iteration prints `rx id=`.

```bash
build_demo board_can_loopback && "$CAP" "$ELF" 'rx id=0x100 len=8 PASS' 15
```

## Linum: connect two controllers

Despite its name, [this demo](../../../witte_linum/components/board_can_loopback/src/root_thread.c)
passes flags `0` to both controllers. The [driver](../../../witte_linum/drivers/can/src/server.c)
only enables internal loopback with `CAN_FLAG_LOOPBACK`. Connect FDCAN1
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
2. In `ulmk_root_thread`, call `board_services_init(info)` once, then
   initialize the extra controller there. Use the **board's** `can.h`:
   [TC275](../../../tc275_lite/drivers/can/include/can.h),
   [P4](../../../esp32p4_ev_function/drivers/can/include/can.h) or
   [Linum](../../../witte_linum/drivers/can/include/can.h). Check for
   `ULMK_TID_INVALID` before making a call.
3. Send, check the return value, receive and compare the payload. Report
   errors via `board_console_*`. Use `board_timer_sleep_us()` between
   iterations. If receive blocks, the next sleep cannot be the cause.

## When the application should travel

For a board-independent interface, register a device and open its path.
The [TC275 variant](../../../tc275_lite/components/board_can_loopback_dm/src/root_thread.c)
registers `/dev/can0`. On the [Linum](../../../witte_linum/board_devices.c)
and [P4](../../../esp32p4_ev_function/board_devices.c), the shared examples
are display and input, not CAN. With the panel attached, try the two
`ulmk_apps` roots separately:

```bash
build_demo display_hello && "$CAP" "$ELF" 'display_hello: PASS' 10
build_demo display_touch && "$CAP" "$ELF" 'press' 15
```

Look for a blue frame first. In the second run touch the panel during the
capture. `display_touch: ready` only means `/dev/input0` opened; `press`
requires an input event.

Next: [Implement a driver call](../developer-guide/index.md).
