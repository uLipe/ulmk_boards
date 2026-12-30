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
| [pinmux](pinmux/src/server.c), [gpio](gpio/src/server.c) | Alternate function, pulls, direction and levels. Active-low green PG2, red PB2, blue PG3. Generic EXTI subscription returns `ULMK_ENOTSUP`. |
| [uart](uart/src/server.c), [console](../board_console.c) | USART1 remains available. Console messages and kernel diagnostics use [RTT](../board_rtt.c). |
| [timer](../board_timer.c), [pwm](pwm/src/server.c) | TIM2 measures time at 240 MHz; sleeps round up to milliseconds via SysTick. TIM12 CH1 PH6 drives the backlight, TIM4 CH2 PB7 the buzzer. |
| [can](can/src/server.c) | FDCAN1 PH13/PH14 and FDCAN2 PB12/PB13 share message RAM. The demo uses two controllers at 500 kbit/s, not internal loopback. |
| [qspi](qspi/src/server.c) | W25Q128, PF6–10 and PG6. Hold WP# and HOLD# high in single-line SPI mode. `qspi_cmd_read` and `qspi_read` wait for transfer completion. |

## Share DMA without sharing registers

One [DMA server](dma/src/server.c) maps DMA1 and DMAMUX1 as separate
resources. It tracks an owner per slot and copies data through IPC. Each
buffer occupies its own 32-byte cache line. ARM starts the transfer; WAIT
starts the caller's timeout in milliseconds and consumes the completion,
including an IRQ that arrived before WAIT. Do not reuse an armed slot.

[ADC](adc/src/server.c) uses slot 0 for a two-byte conversion. The
[I2C3 backend](i2c/src/hardware.c) uses slots 1 and 2 for TX and RX. It
checks STOP and errors separately from DMA completion. I2C supports 100
and 400 kHz; the touch setup selects 400 kHz.

[Touch](touch/src/server.c) uses the FT5446 at `0x38` on I2C3 (PH7/PH8,
400 kHz). Its own server maps EXTI and SYSCFG to handle the active-low
PH9 interrupt on EXTI9. A generic GPIO subscription is not needed.

## Start only the requested panel services

From the root, call [board_panel_init](../board_services.h) **instead of**
`board_services_init`. Pass `BOARD_PANEL_DISPLAY`, `BOARD_PANEL_TOUCH` or
their bitwise OR. Check for `ULMK_OK` before starting consumers. A partial
failure is not safe to retry. The [startup code](../board_services.c)
shares console, timer and pinmux without initializing the board LEDs.

- Touch: bring up DMA and I2C, probe the FT5446, then start touch. No SDRAM,
  display or backlight is needed. [board_touch_xy](../components/board_touch_xy/src/root_thread.c)
  checks `touch_wait` and `touch_read_xy` before printing coordinates.
  With [touch_poll](touch/include/touch.h), `1` means pressed with valid
  coordinates, `0` released and a negative value an error.
- Display: check the boot SDRAM resource, start LTDC, turn the display on
  with `display_on(1)` and enable the PWM backlight. This does not start touch.

## Present a frame

Call [display_fb_base()](display/include/display.h) once in the drawing
thread with `ULMK_CAP_MAP_SHARED`. Stop on `NULL`. `display_fb(0u)` and
`display_fb(1u)` return addresses, not permission to access memory.
Two 1024×600 RGB565 frames occupy `0x258000` bytes. The 5 MiB LVGL pool
starts immediately after them, as defined in [board_config.h](../board_config.h).

Use `display_present(fb)` for a full frame. For partial updates, pass
`struct display_rect` entries to `display_present_rects(fb, rects, count)`.
The [client](display/src/client.c) sends geometry inline, not a pointer to
the list. The [LTDC server](display/src/server.c) handles cache maintenance
and synchronizes the switch to vertical blanking. Check the return value
before reusing a buffer. A lit backlight does not prove a successful reload.

Next: [Follow the flash identification request](../../docs/en/developer-guide/index.md).
