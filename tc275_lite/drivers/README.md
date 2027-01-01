# TC275 Lite drivers: from the root thread to a peripheral

[![Leia esta documentação em Português (Brasil)](../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

[All boards](../../README.md) · [First project](../README.md) · [Example projects](../components/README.md) · [HIL](../scripts/README.md)

## Start the services your application needs

The ADC manifest requires
`ulmk_userspace_drivers` and selects `adc0`. In the DTS,
`adc0` needs the VADC resource and depends on `base`, which starts the
board services. The `root`
checks `ulmk_device_manager_init(info)` before opening `/dev/adc0`.
Do not start the same services manually or retry a partial startup.

`console` starts pinmux and serial without the tick. `uart0` depends on
`console` and publishes the existing ASCLIN instance at `/dev/uart0`.
`base` also depends on `console` and adds the timer, GPIO and LEDs.
Select `console` alone when the application must own STM0.

The `scanner` selects
`i2c0` and opens `/dev/i2c0`. Opening the path does not prove that a slave
replied. The early setup programs the divider under
EndInit. Portable clients live in `../ulmk_userspace_drivers`; native
consumers such as the [AMP port](../amp/README.md) have their own startup.

## Follow a CAN receive request

![An application calls an IPC client; the driver server accesses the controller, receives an IRQ notification and replies to the client](../../docs/assets/diagrams/driver.en.png)

[Draw.io source](../../docs/assets/diagrams/driver.en.drawio)

1. The application
   opens `/dev/can0` without IPC. The typed client in `<ulmk/can.h>` sends
   receive requests directly to the instance endpoint, without register access.
2. The CAN server backend maps MultiCAN. TX and RX share an IRQ.
   During the single 20 ms kernel wait for TX, it masks the RX interrupt
   without disabling the receive object. No timer mapping is needed.
   Successful TX requires `TXPND` with `TXRQ` clear, not a received frame.
   The server checks `NEWDAT` and blocks on a notification if needed.
3. The server reads the frame and replies over IPC. The client unpacks
   the result. The application prints it through `board_console`,
   another IPC client of ASCLIN, which uses TX/RX
   interrupts. The RAM log is `g_ulmk_console_log`.

## Assign access by device

`board.dts` gives devices separate IDs, not a grant
over the entire `PERIPH` range. After `.bss` clearing the BSP checks
module clocks before publishing probed resources. Give hardware servers
`ULMK_CAP_MAP_PERIPH` and their device bit at creation. They map the
whole device block themselves. Only IRQ consumers need `ULMK_CAP_IRQ`.

| Owner | Access in the regular BSP |
|---|---|
| Pinmux | Maps supported PORTs on demand. GPIO, ASCLIN, CAN, I2C and PWM request pad operations by IPC, including the CAN enable pin. |
| GPIO | Maps only `SCU_ERU` (23), not the watchdog or PLL. |
| Console front end | No MMIO capabilities. |
| Kernel | SRC, INT, CPU control and STM2 stay private. `ulmk_irq_bind_hw()` accepts an SRC address without a userspace SRC mapping. The [dual profile](../amp/README.md) has a different inventory. |

`board_timer_init` maps STM0 (21) read-only for the
root and starts the tick. Another thread with explicit capabilities needs
peripheral mapping rights, `ULMK_BOARD_RESOURCE(STM0)` and a successful
`board_timer_map_clock()` before `board_timer_now_ticks()`. Sleeping needs
none of these: `board_timer_sleep_us()` rounds up to whole milliseconds,
minimum one, and calls `ulmk_sleep_ms()`. `silicon_irq_stress` skips the
tick and uses STM0 read/write instead. STM1 (22) is available to UP
applications only; in SMP it belongs to CPU1.

## Device limits on this board

| Service | Routing and limits |
|---|---|
| ADC | Logical channel 0, 12 bits, nominal reference 3300 mV. The driver waits up to 10 ms for a result and discards late conversions. |
| GPIO | Four edge subscriptions on ERU-routable pins. Button1 (P00.7) has no route. `gpio_led_notify` samples it every 20 ms and can miss short presses. |
| INPUT | `/dev/input0` uses GPIO over IPC without MMIO. Active-low Button1 reports `KEY_ENTER` and `SYNC`. The application debounces samples. |
| UART | Shares ASCLIN0 with the console. The FIFO interrupt does not confirm the last bit on the wire, so `drain` returns `ULMK_ENOTSUP`. |
| PWM | Channels 0 and 1 drive active-low LED1 and LED2. GTM FXCLK1 runs at 6.25 MHz. Periods of 2–65535 ticks give a nominal range of 96–3,125,000 Hz. |
| I²C | I2C0 at 100 kHz, up to 8 bytes per phase. Each packet or explicit STOP waits up to 5 ms for its event. A combined read holds the bus between packets. |
| CAN | MultiCAN supports 125, 250 and 500 kbit/s. Internal loopback runs from node 0 to node 1. |

## Hardware reference

| Item | Constraint |
|---|---|
| CPU0 | TC1.6E (1.6.1), unlike `qemu_tc3xx` (1.6.2). DSPR0 is **112 KiB**, `0x70000000`–`0x7001BFFF`. `0x7001C000` starts reserved space (class 4). Do not size it as 120 or 240 KiB. |
| Clocks and wiring | 20 MHz crystal, CPU 200 MHz, STM and GTM 100 MHz. ASCLIN0 TX P14.0 / RX P14.1 uses `ULMK_BOARD_FA_HZ` = Baud2 = `fMAX / BAUD2DIV` = 200 MHz, not the bus clock. |
| Tick | STM0 base `0xF0000000`, CMP0/SR0 at SRC `0xF0038490`, SRE bit 10, SRPN 2. |
| Boot | BMHD0 executes from the view at `0xA0000000`, loads at `0x80000000` (`KERNEL_FLASH_NC`, historical name). Layout must keep `_start` at STAD `0xA0000020`; CRC must match. |
| Data | Low 24 KiB on each secondary reserved for kernel use. `USER_HEAP` is 64 KiB in DSPR1 at `0x60008000` (24). Shared LMU is 32 KiB at `0x90000000`; alias `0xB0000000` is not another bank. |
| MPU | 16 data and 8 code ranges per core ([TC27x-D manual §5.8.3](https://www.infineon.com/assets/row/public/documents/10/44/infineon-tc27x-d-step-usermanual-en.pdf)). Lazy windows rotate from DPR15 back to `ULMK_ARCH_MPU_USER_DPR_BASE`. |

### Why CPU0 reserves 272 contexts

Each context save area (CSA) is 64 bytes. With 256 frames,
`silicon_pool_exhaust` UP hit `FCX=0` (class 3) with 24 yielding threads
plus board services. A suspended syscall can retain an entire call chain,
not just the two initial frames. `memory.ld` now reserves
272 frames (17 KiB) on CPU0 and 128 on each secondary. The extra 1 KiB
comes from DSPR0, not the heap. The test still reaches 24 threads before
exhaustion and checks thread, endpoint and notification recovery. This
measurement is not a limit for applications with different call depths.

## Reference

- [`components/board_adc_pot/CMakeLists.txt`](../components/board_adc_pot/CMakeLists.txt) — ADC manifest
- [`dts/board.dts`](../dts/board.dts) — DTS
- [`board_services.c`](../board_services.c) — board services
- [`components/board_adc_pot/src/root_thread.c`](../components/board_adc_pot/src/root_thread.c) — root
- [`components/board_i2c_scanner/src/root_thread.c`](../components/board_i2c_scanner/src/root_thread.c) — scanner
- [`board_init.c`](../board_init.c) — early setup
- [`components/board_can_loopback/src/root_thread.c`](../components/board_can_loopback/src/root_thread.c) — application
- [`can/src/hardware.c`](can/src/hardware.c) — CAN server backend
- [`board_console.c`](../board_console.c) — board_console
- [`asclin/src/hardware.c`](asclin/src/hardware.c) — ASCLIN
- [`pinmux/src/hardware.c`](pinmux/src/hardware.c) — Pinmux
- [`gpio/src/hardware.c`](gpio/src/hardware.c) — GPIO
- [`board_timer.c`](../board_timer.c) — board_timer_init
- [`button/src/hardware.c`](button/src/hardware.c) — INPUT
- [`board_config.h`](../board_config.h) — Clocks and wiring
- [`bmhd.c`](../bmhd.c) — BMHD0
- [`bmhd.ld.in`](../bmhd.ld.in) — Layout
- [`tools/gen_bmhd_crc.py`](../tools/gen_bmhd_crc.py) — CRC
- [`memory.ld`](../memory.ld)
