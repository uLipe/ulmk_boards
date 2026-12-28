# What changes when you change boards?

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/overview/index.md)

On the Linum, `board_blinky` toggles a green LED. On the P4 it toggles a
backlight pin. On the TC275 two LEDs alternate while a command prompt stays
active. The name selects an experiment; the board selects its implementation.
Compare the roots for [Linum](../../../witte_linum/components/board_blinky/src/root_thread.c),
[P4](../../../esp32p4_ev_function/components/board_blinky/src/root_thread.c) and
[TC275](../../../tc275_lite/components/board_blinky/src/root_thread.c).

## Choose by what you can observe

| Kit | First observation | Next experiment | Cores |
|---|---|---|---|
| [TC275 Lite](../../../tc275_lite/README.md) | USB serial prompt, `status` | Internal CAN echo, then one worker per core | 1 or 3 TriCore |
| [Linum](../../../witte_linum/README.md) | Green LED, console in memory via J-Link | Probe external RAM before drawing on the panel | 1 Cortex-M7 |
| [P4 Function EV](../../../esp32p4_ev_function/README.md) | Repeating serial messages, even without the custom backlight jumper | Compare two SPI controllers, then try the display | 1 or 2 RISC-V |

## From reset to an application

Three sibling checkouts contribute to one executable. `ulmk` contains the
kernel, architecture startup and build tool. `ulmk_boards` supplies one
board support package (BSP), including its hardware-specific demos.
`ulmk_apps` supplies portable components, device classes and silicon cases.
The firmware runs on the kit; the development container only builds it on
the two targets that use the container toolchain.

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
interrupt notifications; the server handles the transfer and replies. A
portable client can also open a name such as `/dev/disp0`. The board
[registers an adapter](../../../esp32p4_ev_function/board_devices.c) for that
name so the client need not know how pixels reach this panel.

Start with one core, one root and a signal you can see. That gives you a
known image to return to when the next peripheral stays silent.

Next: [Build, flash and observe the first boot](../getting-started/index.md).
