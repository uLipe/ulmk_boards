# ulmk on real boards

[![Leia esta documentação em Português (Brasil)](docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

Start with a blinking light. Then send a frame and watch it come back.
This repository supplies the wiring definitions, drivers and examples that
let the same microkernel run on three different kits.

## Choose a kit

| If you want to… | Open the board guide |
|---|---|
| Follow the frame experiment or run on three cores | [Infineon AURIX TC275 Lite Kit](tc275_lite/README.md) |
| Drive a parallel display and read touch on a single core | [Witte Technology Linum](witte_linum/README.md) |
| Drive a serial display or split work across two cores | [Espressif ESP32-P4 Function EV Board](esp32p4_ev_function/README.md) |

## Read in order

1. [What the board supplies](docs/en/overview/index.md)
2. [Build, flash and observe the first boot](docs/en/getting-started/index.md)
3. [Add a peripheral to the experiment](docs/en/user-guide/index.md)
4. [Follow a driver call through an interrupt](docs/en/developer-guide/index.md)
5. [Bring up a new board](docs/en/porting/index.md)

Already at the bench? Keep the [command and source reference](docs/en/reference/index.md) open.
