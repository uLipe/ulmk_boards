# Bring up a new board

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/porting/index.md)

Start with a chip whose architecture ulmk already supports. A board port
describes memory, clocks, wiring and services. A new instruction set or
trap return sequence needs a kernel architecture port first.

## 1. Get a link map before touching the target

Create a sibling of the existing board directories. Use the nearest
architecture as a guide, not its addresses. Start with these inputs:

| Input | Decisions to make |
|---|---|
| [board.cmake](../../../witte_linum/board.cmake) | Set `UL_BOARD_ARCH`, `ULMK_BOARD_CPU`, sources, include directories and compiler flags. Match the floating-point ABI. |
| [board_config.h](../../../witte_linum/board_config.h) | Define core count, clocks, interrupt numbers, pin choices and mapping sizes. Begin with one active core. |
| [memory.ld](../../../witte_linum/memory.ld) | Reserve stacks, alignment and architecture features. Count the memory actually available after boot reservations. |
| [dts/board.dts](../../../witte_linum/dts/board.dts) | Name physical banks, give exported resources stable IDs and kinds, and mark resources that require probing. |

With `dts/board.dts`, the kernel build generates `resources.ld`,
`resources.c` and `ulmk/resources.h`. Do not duplicate a generated memory bank. Check the
[TC275 boot header](../../../tc275_lite/bmhd.ld.in) for an example of a board-specific
section. Keep physical addresses, clocks, pins and interrupts consistent with
the chip manual. The DTS describes hardware, not source paths or application
policy. Check generated IDs, base addresses and sizes against every requested
window. On Linum, DMA1 and DMAMUX1 are distinct resources: never authorize a
single window spanning both just because their registers are adjacent.

## 2. Reach the root on one core

Keep interrupts off and limit `ulmk_board_init()` to prerequisites such
as flash wait states, clocks and memory. It runs before `.data` copying
and `.bss` clearing: no initialized globals, syscalls or server creation.
For optional RAM, record the probe outside cleared memory and expose
readiness through `ulmk_board_ready_resources()` as in the
[Linum startup](../../../witte_linum/board_init.c). A failed probe must
not give the root a usable descriptor.

Provide the required board hooks as strong definitions. Gate optional
ones by configuration. A silent [printk hook](../../../tc275_lite/board_printk_stub.c)
is a deliberate console choice, not a reason to add a weak fallback.
Implement board services and the console path needed by the first root.
From `ulmk/`, replace `my_board` with the new directory name:

```bash
python3 tools/dev.py build --board ../ulmk_boards/my_board \
    --clean --no-components --component hello_world
```

Inspect the entry address, load segments and stack bounds. Write a
board-specific programmer that verifies the image and resumes execution.
Document how to recover the target **before** the first flash.

## 3. Prove time and interrupt delivery

Make a periodic output change using a [timer service](../../../witte_linum/board_timer.c).
On both kits, `board_timer_sleep_us()` rounds up to whole milliseconds
(minimum one) and uses `ulmk_sleep_ms()`. For example, 200 µs requests 1 ms,
not a 200 µs deadline. Tick granularity and scheduling also affect wakeup.
Starting the tick does not grant access to the measurement counter (STM0 on
TC275, TIM2 on Linum). `board_timer_init()` starts the tick even if mapping
fails. Use `board_timer_map_clock()` in an authorized reader without an
inherited map and `board_timer_sleep_us_checked()` to detect sleep errors.

Arm the event and block on a notification, never poll a counter. For a chip
with an interrupt matrix, route lines on bind through the board IRQ hooks.
Keep tick, inter-core and peripheral interrupts at one priority level.
Scheduling belongs at trap or interrupt exit.

## 4. Add one driver, then increase the load

Register a single [root component](../../../witte_linum/components/board_qspi_jedec/CMakeLists.txt)
under `components/`. Follow the [client/server contract](../developer-guide/index.md).
Check the first response, the second response and the error case. Re-run
the original console and timing demos after shared clock or pin changes.
For a multicore target, bring up secondary stacks and a real inter-core
interrupt before enabling `--enable-smp`. Verify a remote wake while the
other core is idle; polling in idle would hide a missing interrupt.

## 5. Add a controller backend

Keep the public API free of vendor types. The client and server share a
private codec. The server serializes requests, validates lengths and owns
deadlines, completion and replies. Select a backend at build time by
controller family. Put register order, events, recovery and barriers there,
not IPC decoding. Do not include another driver's private headers.

- [TC275](../../../tc275_lite/deps/README.md): prefer compatible iLLD functions,
  then Std or inline helpers, then IFX register definitions. Check for `mfcr`
  and EndInit dependencies before calling anything from userspace.
- [Linum](../../../witte_linum/deps/README.md): prefer STM32Cube LL. Consider HAL
  only if it does not take over SysTick, block internally or rely on unavailable
  callbacks. There is no dedicated QSPI LL in this package; use CMSIS Device
  fields when no suitable operation exists.
- For manual access, record the operation, context, rejected API, reason,
  alternative and test. Never depend on initialized globals in early boot.

The portable contracts live in `../ulmk_userspace_drivers/classes/`.
Compare `pwm/_hardware.h` with both backends. The
[TC275 backend](../../../tc275_lite/drivers/pwm/src/hardware.c) uses a fixed
clock, defaults to 1 kHz for zero frequency and clamps duty above 1000.
The [Linum backend](../../../witte_linum/drivers/pwm/src/hardware.c) supports
a prescaler and rejects those inputs. Test independent channels, rounding
and 0/100% duty on each. For I2C see `i2c/_hardware.h`.
Test each length limit, NACK,
arbitration loss and recovery. A STOP
followed by START is not a repeated START. Record hardware results separately:
kit, build, wiring, marker and recovery procedure. A scanner with no slave
cannot prove a successful transfer; GPIO needs a button press and external
CAN needs another node. Linum HIL remains pending without the kit.

### Historical baseline of the native pilots

These observations describe the original BSP pilots, not guarantees of
the PURE classes. Validate each backend against the current class contract.

| Class | Peripheral | Reuse boundary |
|---|---|---|
| B — common server | PWM | Same codec and server. The client preserves the input limits and error codes of each API. |
| B — common server | I2C | TC275: FIFO, 8 bytes, separate write and read calls. Linum: DMA, 16 bytes, combined operation with up to 4 bytes written and 16 read in one call. |
| C — similar API | GPIO, CAN and ADC | Linum has no implemented ERU equivalent. MultiCAN TX completion differs from queuing an FDCAN message. A VADC conversion and an ADC DMA transfer have different buffer ownership. |
| D — specific | GPSR, LTDC, FT5446 | Routing, panel and kit topology stay in the BSP. |

Neither pilot originally reached class A (common client, codec and server). Run the
[conformance vectors](../../../tests/portable/Makefile) before promoting a
controller. Linum only publishes LTDC after SDRAM and PLL3 pass their boot
checks. The server never maps RCC; loss of the pixel clock does not prevent
touch-only operation.

Next: [Command and source reference](../reference/index.md).
