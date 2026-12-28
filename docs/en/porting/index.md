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
`resources.c` and `ulmk/resources.h`. Linum leaves the `MEMORY` block to
that generator. Without a board tree, supply it directly as in the
[P4 map](../../../esp32p4_ev_function/memory.ld). Do not declare a bank
twice. Check `KERNEL_FLASH`, `KERNEL_RAM`, `SHARED_RAM` and `PERIPH`
against the chip manual. Keep boot headers and any section overrides
local to the board, for example [P4 vectors](../../../esp32p4_ev_function/vectors.ld.in).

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
Linum sleeps via `ulmk_sleep_ms()` and uses TIM2 only to measure time.
For peripheral events, arm the event and wait for a notification; do not
spin on a counter. If the chip
has an interrupt matrix, use `ULMK_CONFIG_BOARD_IRQ_CTRL` and implement
the [connect/disconnect hooks](../../../esp32p4_ev_function/board_irq.c)
so binding routes the line. Keep tick, inter-core and peripheral interrupts
at one priority level. Scheduling belongs at trap or interrupt exit.

## 4. Add one driver, then increase the load

Register a single [root component](../../../witte_linum/components/board_qspi_jedec/CMakeLists.txt)
under `components/`. Follow the [client/server contract](../developer-guide/index.md).
Check the first response, the second response and the error case. Re-run
the original console and timing demos after shared clock or pin changes.
Only then add external buffers, cache maintenance and display adapters.

For a multicore target, bring up secondary stacks and a real inter-core
interrupt before enabling `--enable-smp`. Compare [P4 CPU startup](../../../esp32p4_ev_function/board_smp.c).
Verify a remote wake while the other core is idle; polling in idle would
hide a missing interrupt. Record the exact build, wiring, success marker
and recovery procedure for each case.

Next: [Command and source reference](../reference/index.md).
