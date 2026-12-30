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
`0x53444641` on failure. The [userspace check](../board_sdram.c) temporarily
overwrites two words, cleans and invalidates the cache, checks the pattern
and restores the words. Run it before drawing, never on an active buffer.

## Select the controller

| Service | Hardware and ownership |
|---|---|
| [pinmux](pinmux/src/hardware.c), [gpio](gpio/src/hardware.c) | Alternate function, pulls, direction and levels. Active-low green PG2, red PB2, blue PG3. Generic EXTI subscription returns `ULMK_ENOTSUP`. |
| [uart](uart/src/hardware.c), [console](../board_console.c) | USART1 remains available. `drain` waits for transmission complete (TC), not just an empty register (TXE). Console messages and kernel diagnostics use [RTT](../board_rtt.c). |
| [timer](../board_timer.c) | TIM2 measures time at 240 MHz; sleeps round up to milliseconds via SysTick. |
| [pwm](pwm/src/hardware.c) | TIM12 CH1 PH6 drives the backlight, TIM4 CH2 PB7 the buzzer. Both outputs are active high, with a nominal range of 1 Hz to 120 MHz. |
| [can](can/src/hardware.c) | FDCAN1 PH13/PH14 and FDCAN2 PB12/PB13 share message RAM. TX confirmation requires TC and TXBTO with TXBRP clear. The demo uses two controllers at 500 kbit/s, not internal loopback. |
| [qspi](qspi/src/server.c) | W25Q128, PF6–10 and PG6. Hold WP# and HOLD# high in single-line SPI mode. `qspi_cmd_read` and `qspi_read` wait for transfer completion. |

## Share DMA without sharing registers

One [DMA server](dma/src/hardware.c) maps DMA1 and DMAMUX1 as separate
resources. It tracks an owner per slot and copies data through IPC. Each
buffer occupies its own 32-byte cache line. ARM starts the transfer; WAIT
starts the caller's timeout in milliseconds and consumes the completion,
including an IRQ that arrived before WAIT. Do not reuse an armed slot.

[ADC](adc/src/hardware.c) uses slot 0 for a 16-bit conversion on logical
channels 0–9 and waits up to 100 ms for DMA. `reference_mv = 0` means the
reference voltage is unknown.

The [I2C3 backend](i2c/src/hardware.c) uses slots 1 and 2 for TX and RX
at 100 or 400 kHz, up to 16 bytes per phase. It waits up to 10 ms for DMA,
then up to 5 ms for TC or STOP. A combined read uses SOFTEND for the write,
a repeated START and AUTOEND for the read.

[Touch](touch/src/hardware.c) uses the FT5446 at `0x38` on I2C3 (PH7/PH8,
400 kHz). Its own server maps EXTI and SYSCFG to handle the active-low
PH9 interrupt on EXTI9. A generic GPIO subscription is not needed.

## Start only the requested panel services

Select `screen0`, `input0` or both in the image profile. The [DTS](../dts/board.dts)
describes dependencies; the [BSP](../board_services.c) supplies the startup
functions. Call `ulmk_device_manager_init(info)` once from root and check
for `ULMK_OK` before starting consumers. Do not repeat a partial startup.

- Touch: `input0` depends on `i2c0`. [board_touch_xy](../components/board_touch_xy/src/root_thread.c)
  opens `/dev/input0` and consumes INPUT events. It needs neither the
  display nor its backlight.
- Display: `screen0` depends on `pwm0` and requires LTDC and SDRAM. It does
  not start touch. The consumer opens `/dev/screen0`.

## Present a frame

Use `<ulmk/screen.h>` in the drawing thread. Check `ulmk_screen_map`
before drawing. The thread needs `ULMK_CAP_MAP_SHARED` and access to the
SDRAM resource; opening the path does not grant memory access.
Two 1024×600 RGB565 frames occupy `0x258000` bytes. The 5 MiB LVGL pool
starts immediately after them, as defined in [board_config.h](../board_config.h).

The SCREEN client presents full frames or dirty rectangles directly to
the common SCREEN server started by the [BSP](display/src/server.c). The [LTDC backend](display/src/hardware.c) handles cache maintenance
and synchronizes the switch to vertical blanking. It waits up to 100 ms
for the line interrupt. A timeout does not cancel the pending switch:
stop using both buffers if presentation fails.

Next: [Follow the flash identification request](../../docs/en/developer-guide/index.md).
