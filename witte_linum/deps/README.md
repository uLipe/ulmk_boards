# Linum dependencies: STM32 headers and the RTT console

[![Leia esta documentação em Português (Brasil)](../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

## Fetch the sources

From `ulmk/`, with Git and network access, run:

```bash
../ulmk_boards/witte_linum/deps/fetch.sh
```

`fetch.sh` checks existing Git checkouts against the tags below.
It stops on a missing tag or a different commit without deleting local files.
It does not verify uncommitted edits. Use clean checkouts for measurements.

| Destination | Source revision on a fresh fetch | Required file |
|---|---|---|
| `cmsis_device_h7` | ST `v1.10.7` | `Include/stm32h753xx.h` |
| `cmsis_core` | ST `v5.9.0` | `Core/Include/core_cm7.h` |
| `stm32h7xx_hal_driver` | ST `v1.11.6` | `Inc/stm32h7xx_ll_gpio.h` |
| `rtt` | SEGGER RTT `V8.58.0` | `RTT/SEGGER_RTT.c` |

## What gets linked

`stm32ll.cmake` selects CMSIS register definitions and
STM32 LL inline functions. `board_ll.h` collects the headers;
`board.cmake` selects `STM32H753xx` and `RTT_USE_ASM=0`.
No Cube HAL `.c` files or `HAL_*` runtime are linked. Clock setup lives
in `board_init.c`; controllers without LL coverage, such
as FDCAN, use CMSIS definitions directly.
The USART1 backend uses LL for the FIFO
and baud rate, but CMSIS for direction and event selection. Those LL helpers
use exclusive accesses on Device memory. Only the server writes CR1.

`rtt.cmake` does compile `SEGGER_RTT.c`. The local
configuration sets 4096 bytes upstream and 64 bytes
downstream. This is the console transport, independent of USART1.
If configuration stops on a missing file, check the table and the actual
revision before rebuilding. LVGL belongs to `ulmk_apps/deps/lvgl` for
the benchmark; this fetch script does not install it.

Next: [Build the first Linum image](../README.md).

## Reference

- [`fetch.sh`](fetch.sh)
- [`stm32ll.cmake`](stm32ll.cmake)
- [`board_ll.h`](board_ll.h)
- [`board.cmake`](../board.cmake)
- [`board_init.c`](../board_init.c)
- [`drivers/can/src/hardware.c`](../drivers/can/src/hardware.c) — FDCAN
- [`drivers/uart/src/hardware.c`](../drivers/uart/src/hardware.c) — USART1 backend
- [`rtt.cmake`](rtt.cmake)
- [`SEGGER_RTT_Conf.h`](SEGGER_RTT_Conf.h) — configuration
