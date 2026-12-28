# P4 drivers: follow a transfer from memory to the panel

[![Leia esta documentação em Português (Brasil)](../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

After [first boot](../README.md), separate three milestones: the CPU can
read external RAM, DMA can read the same bytes, and the panel consumes
them at the right rate. A successful memory probe only establishes the first.

## Boot and memory boundaries

The rev1 layout in [memory.ld](../memory.ld) reserves 128 KiB for L2 at
the bottom of HP SRAM. The bootloader loads kernel code into internal RAM;
the application executes in place from flash.

| Region | Base and size | Constraint |
|---|---|---|
| `KERNEL_FLASH` | `0x40000020`, 2 MiB | Image header offset; [app descriptor](../app_desc.ld.in) and user code |
| `KERNEL_IRAM` | `0x4FF20000`, `0xCBD0` bytes | [Startup and traps](../vectors.ld.in), [kernel text](../kernel_text.ld.in) |
| ROM workspace | `0x4FF2CBD0` up to `0x4FF40000` exclusive | Keep `.bss` away from `rom_spiflash_legacy_*` pointers |
| `KERNEL_RAM` | `0x4FF40000`, 384 KiB | [Data](../kernel_data.ld.in), BSS, stacks and pool |
| `SHARED_RAM` | `0x50108000`, 32 KiB | LP SRAM |
| PSRAM | `0x48000000`, 8 MiB | Two RGB565 buffers, 64 KiB guard, 5 MiB LVGL heap at `0x48268000` |

[Early setup](../board_init.c) disarms boot watchdogs, restores bus error
responses and selects the [400 MHz CPU clock](../board_cpu_clk.c).
[Board services](../board_services.c) bring up PSRAM after pin setup,
then restore bus fault reporting and timeouts again after ROM calls.

[PMP configuration](../board_config.h) has 16 slots: boot locks 0–2 and
15, [board windows](../board_pmp.c) occupy 9–13 and temporary maps share 14.
`ULMK_ARCH_PMP_URAM_TOR=0`: the rounded user RAM window is broader than
the exact user allocation. Do not assume a strict kernel/user RAM boundary
on this port.

## What owns each transfer?

| Source | Responsibility |
|---|---|
| [pinmux](pinmux/src/server.c), [gpio](gpio/src/server.c), [pwm](pwm/src/server.c) | IOMUX and GPIO matrix, levels, XTAL-clocked LEDC channel 0 on GPIO26. Blinky and backlight share the pad. |
| [uart](uart/src/server.c) | Per-controller servers for UART0–4. The console service writes UART0 FIFO directly with a bounded wait to avoid nested console-to-UART calls. |
| [adc](adc/src/server.c), [dma](dma/src/server.c) | ADC-Digi continuous sampling, REGI2C SAR bias and AHB-PDMA receive. Start `dma_init(0u)` before ADC. The DMA service also supports memory copies. |
| [spi](spi/src/server.c), [gdma_axi](gdma_axi/src/server.c) | Full duplex with separate AXI-PDMA transmit/receive pairs. GPSPI2 pins 2/3/4/5 and GPSPI3 pins 9/10/11/12 in clock/MOSI/MISO/CS order. Software loopback needs MOSI input enabled. |
| [can](can/src/server.c) | TWAI0 self-reception; TX/RX pins 16/17 |
| [i2c](i2c/src/server.c), [touch](touch/src/server.c) | I2C0 SCL/SDA pins 8/7, repeated-start opcode 6; GT911 probes `0x5D` then `0x14` |
| [display_dm](display_dm/src/server.c), [touch_dm](touch_dm/src/server.c) | Class adapters registered by [board_devices](../board_devices.c) for `/dev/disp0` and `/dev/input0` |

The [SPI example](../components/board_spi_loopback/src/root_thread.c)
starts AXI DMA before the two servers. Each sends `A5 5A C3 3C` and
checks all four returned bytes. Completion uses DMA waits, not a poll of
the SPI status register. Reserve MSPI for flash and PSRAM.

## From a framebuffer to pixels

1. [PSRAM setup](../board_psram.c) uses drive strength 2 and 200 MHz DTR.
   [Timing calibration](../board_psram_tune.c) selects the DQS phase and
   delay lines, then refines the AXI window. Check both calibration and
   readback before running LVGL.
2. [Display initialization](display/src/server.c) configures the
   [EK79007 host](dsi/src/dsi.c) without a test pattern: two 1 Gbit/s
   lanes, 48 MHz pixel clock, 1024×600 RGB565. Without PSRAM, small
   software buffers do not establish full panel output.
3. The first flip starts [DW_GDMA feeding the DPI bridge](dsi/src/dsi_fb.c).
   During streaming `dw_gdma_rearm` revalidates the descriptor and restarts
   the channel before the bridge empties. Returning `true` lets the kernel
   acknowledge the interrupt and notify the presenter. Subsequent presents
   discard stale notifications and wait up to 100 ms for a fresh frame.
   `dsi_fb_present_timeouts()` counts missed deadlines.

## Diagnose a stall

- **One core freezes under concurrent DMA.** [sync_map_for](../board_cache.c)
  selects L1 only for HP SRAM and L1 plus L2 for cached external addresses.
  Sending an internal address to L2 can stall a core without a trap or
  inter-core response, leaving `mepc` at the last retired instruction.
- **Corrupt data after a transfer.** Never write through an uncached alias
  and clean stale cached lines over it. SPI buffers each own an aligned
  64-byte line. The display descriptor uses the uncached alias so its
  interrupt callback needs no cache operations.
- **No wakeup.** Check [routing](../board_irq.c) on the CPU executing the
  bind. SYSTIMER uses CLIC slot 16, I2C0 17, DW_GDMA 18 and the software
  IPI 32. These are not board line numbers. The port uses vectored CLIC,
  not PLIC; trap return must preserve `mcause` and restore interrupt level.

Next: [Trace a request and its reply](../../docs/en/developer-guide/index.md).
