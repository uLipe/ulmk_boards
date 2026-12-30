# What changes when you change boards?

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/overview/index.md)

Compare `board_blinky` on [Linum](../../../witte_linum/components/board_blinky/src/root_thread.c)
and [TC275](../../../tc275_lite/components/board_blinky/src/root_thread.c).
One toggles a green LED; the other alternates two LEDs while accepting
console commands. The name selects an experiment, not an implementation.

## Choose by what you can observe

| Kit | First observation | Next experiment | Cores |
|---|---|---|---|
| [TC275 Lite](../../../tc275_lite/README.md) | USB serial prompt, `status` | Internal CAN echo, then one worker per core | 1 or 3 TriCore |
| [Linum](../../../witte_linum/README.md) | Green LED, console in memory via J-Link | Probe external RAM before drawing on the panel | 1 Cortex-M7 |

## From reset to an application

`ulmk` supplies the kernel, architecture startup and build tools.
`ulmk_boards` supplies the selected board support package (BSP) and
hardware demos. Add `ulmk_apps` alongside them for shared applications,
FreeRTOS examples or silicon tests. The native drivers require only the
kernel and BSP with their build dependencies. Each build selects one root.

At reset the privileged code has to make memory and clocks usable before
normal C state exists. Compare [early setup](../../../witte_linum/board_init.c)
with [board services](../../../witte_linum/board_services.c): the latter run
from `ulmk_root_thread(info)`, the first userspace thread. The selected
component supplies that entry point, not a `main()` and not a second kernel.

## System map

An example layout. The services and memory regions depend on the configuration.

![Which parts of a board service run in userspace](../../diagrams/bsp_architecture.png)

[Draw.io source](../../diagrams/bsp_architecture.drawio)

## Where does a driver run?

One executable does not mean one call stack. A client sends a message to a
server thread that owns a controller. The kernel delivers messages and
interrupt notifications; the server handles the transfer and replies. The root selects the instance and starts
its dependencies. The application calls a public function such as
`can_send()`; its client encodes the message without touching registers.
There is no lookup by device name.

Start with one core, one root and a signal you can see. That gives you a
known image to return to when the next peripheral stays silent.

Next: [Build, flash and observe the first boot](../getting-started/index.md).
