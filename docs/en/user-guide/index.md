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
   [TC275](../../../tc275_lite/drivers/can/include/can.h) or
   [Linum](../../../witte_linum/drivers/can/include/can.h). Check for
   `ULMK_TID_INVALID` before making a call.
3. Send, check the return value, receive and compare the payload. Report
   errors via `board_console_*`. Use `board_timer_sleep_us()` between
   iterations. If receive blocks, the next sleep cannot be the cause.

## Move a client to another board

Compare the public headers first. The third argument to `can_init` selects
loopback on TC275 but is a flags mask on Linum. Do not copy a private
message layout into your application. For the former TC275 device paths,
use the [native demo equivalents](../../../tc275_lite/components/README.md).

On **Linum only**, try these `ulmk_apps` roots in separate images. The
first uses the [display client](../../../witte_linum/drivers/display/include/display.h);
the second needs only the [touch chain](../../../witte_linum/drivers/touch/include/touch.h).

```bash
build_demo display_hello && "$CAP" "$ELF" 'display_hello: PASS' 10
build_demo display_touch && "$CAP" "$ELF" 'press' 15
```

Look for a blue frame first. In the second run touch the panel during the
capture. `display_touch: ready` is a startup marker; only `press`
shows an input event.

Next: [Implement a driver call](../developer-guide/index.md).
