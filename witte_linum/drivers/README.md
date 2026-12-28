# Linum drivers: from a pin to a framebuffer

[![Leia esta documentação em Português (Brasil)](../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

The [first boot](../README.md) exercises a pin and the timer. The display
adds three requirements: usable external RAM, a mapping in the thread
that draws, and an interrupt that marks a safe time to switch buffers.

## Memory inventory

[board.dts](../dts/board.dts) includes [zephyr.dts](../dts/zephyr.dts)
and selects resources for ulmk. It is the source of the linker banks
and `ulmk/resources.h`. [memory.ld](../memory.ld) sets stack sizes and
alignment, including 256 KiB for user text and 32 KiB for user RAM.

| Region | Address | Role |
|---|---|---|
| Internal flash | `0x08000000` | 2 MiB, boot image |
| AXI SRAM | `0x24000000` | First 384 KiB for `KERNEL_RAM`; `SHARED_RAM` begins at `0x24060000`, size `0x1FF00` |
| Reserved marker | `0x2407FF00` | Last 256 bytes of AXI SRAM, outside BSS |
| FMC SDRAM | `0xC0000000` | 8 MiB, resource ID 1 only after a successful probe |
| External NOR | QUADSPI | Indirect commands, not RAM at boot |

The [startup probe](../board_init.c) records `0x53444F4B` on success or
`0x53444641` on failure. The [userspace check](../board_sdram.c) writes
the first two words again: run it before any framebuffer occupies them.

## Select the controller

| Service | Hardware and ownership |
|---|---|
| [pinmux](pinmux/src/server.c), [gpio](gpio/src/server.c) | Alternate function, pulls, direction and levels. Active-low green PG2, red PB2, blue PG3. Generic EXTI subscription returns `ULMK_ENOTSUP`. |
| [uart](uart/src/server.c), [console](../board_console.c) | USART1 remains available. Console messages and kernel diagnostics use [RTT](../board_rtt.c). |
| [timer](../board_timer.c), [pwm](pwm/src/server.c) | TIM2 measures time at 240 MHz; sleeps round up to milliseconds via SysTick. TIM12 CH1 PH6 drives the backlight, TIM4 CH2 PB7 the buzzer. |
| [can](can/src/server.c) | FDCAN1 PH13/PH14 and FDCAN2 PB12/PB13 share message RAM. The demo uses two controllers at 500 kbit/s, not internal loopback. |
| [qspi](qspi/src/server.c) | W25Q128, PF6–10 and PG6. Hold WP# and HOLD# high in single-line SPI mode. `qspi_cmd_read` and `qspi_read` wait for transfer completion. |

## Share DMA without sharing registers

The [DMA service](dma/src/server.c) owns DMA1 and DMAMUX with a worker
per stream slot. Data crosses the interface through copy-in/copy-out IPC.
The [ADC](adc/src/server.c) uses slot 0 for a two-byte one-shot conversion;
`adc_scan_all` performs ten reads. The [I2C3 driver](i2c/src/server.c)
uses slots 1 and 2 for TX and RX, plus the event interrupt. Both initialize
DMA from their initialization paths in the root thread.

[Touch](touch/src/server.c) uses the FT5446 at `0x38` on I2C3 (PH7/PH8,
400 kHz). Its own server maps EXTI and SYSCFG to handle the active-low
PH9 interrupt on EXTI9. A generic GPIO subscription is not needed.

## Present a frame

[board_devices_register](../board_devices.c) starts the display, maps
SDRAM for the root, registers [display_dm](display_dm/src/server.c),
sets the backlight and starts I2C before touch and [touch_dm](touch_dm/src/server.c).
The device names are `/dev/disp0` and `/dev/input0`.

Mappings are per thread. A drawing worker needs `ULMK_CAP_MAP_SHARED`
and must call `board_devices_map_fb()` before accessing pixels. Use
`ULMK_MMAP_SHARED` with Normal memory attributes, not a Device mapping.
Two 1024×600 RGB565 frames occupy `0x258000` bytes. The 5 MiB LVGL pool
starts immediately after them, as defined in [board_config.h](../board_config.h).

The [LTDC server](display/src/server.c) handles `display_write` and
`display_flip`. It programs the shadow address, requests reload at vertical
blanking and blocks for the line interrupt. A working backlight without
updates is a reason to check the mapping and reload notification separately.

Next: [Follow the flash identification request](../../docs/en/developer-guide/index.md).
