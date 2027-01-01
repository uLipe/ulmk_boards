# Bring up a new board

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/porting/index.md)

Start with a chip whose architecture ulmk already supports. A board port
describes memory, clocks, wiring and services. A new instruction set or
trap return sequence needs a kernel architecture port first.

## 1. Get a link map before touching the target

For a repeatable first build, use the Linum as the starting point for a
variant with the same STM32H753, memory and wiring. Prepare the [dependencies](../getting-started/index.md)
first. From `ulmk/` on the host, create a **new** sibling directory once:

```bash
BOARD=../ulmk_boards/my_board
test ! -e "$BOARD" && cp -a ../ulmk_boards/witte_linum "$BOARD"
```

Stop if the destination exists. Work in the copy; do not commit fetched
dependencies or use the copied programmer on a different target. For another
chip, start from its memory map and schematic. These are the inputs to adapt,
not a mandatory directory layout for every peripheral:

```text
my_board/
  board.cmake, board_config.h, memory.ld
  dts/board.dts, dts/zephyr.dts
  board_init.c, board_system.c, board_cache.c, board_printk.c
  board_services.c, board_console.c, board_rtt.c, board_timer.c, board_leds.c
  drivers/                 controller backends and startup
  components/board_blinky/ CMakeLists.txt and src/root_thread.c
```

In `board.cmake` select the port and match the floating-point ABI. This
prefix lets `dev.py` mount the sibling `common/` used by the Linum.

<!-- example: witte_linum/board.cmake#cpu -->
```cmake
set(UL_BOARD_ARCH "arm")
set(UL_BOARD_USES_COMMON 1)
set(ULMK_BOARD_CPU "cortex-m7")

# The H753 FPU is double precision (fpv5-d16), which is also what CubeIDE
# emits — matching it keeps SDK consumers from having to retune the project.
# ABI follows ULMK_CONFIG_FPU.
include("${_ULMK_REPO_ROOT}/cmake/arm_fpu.cmake")
ulmk_arm_float_flags(cortex-m7 fpv5-d16)
```

List sources in `ULMK_BOARD_SOURCES`, public include paths in
`ULMK_BOARD_INCLUDES` and chip flags in `ULMK_BOARD_CFLAGS`. In `board_config.h`
set one active CPU, MPU region count, clock frequencies, pins and IRQ slots.
In `memory.ld` specify stack reservations, MPU and user area alignment and
architecture features. This is the complete Linum input:

<!-- example: witte_linum/memory.ld -->
```ld
/* witte_linum/memory.ld — STM32H753ZI Layer 3 chip input. */
/* MEMORY is generated from dts/board.dts. */

ULMK_KERNEL_STACK_SIZE = 0x1000;
ULMK_ISR_STACK_SIZE    = 0x0800;
ULMK_MPU_ALIGN         = 32;

/* PMSAv7 power-of-two regions: see linker/kernel/user_ram_start.ld.in. */
/* One eighth of flash: large userspace images can use the last seven subregions. */
ULMK_USER_TEXT_ALIGN   = 0x40000;
ULMK_USER_RAM_ALIGN    = 0x8000;

HAVE_CSA        = 0;
HAVE_SMALL_DATA = 0;
HAVE_BMHD       = 0;
```

In `dts/board.dts`, name the physical banks after subtracting any bootloader
reservations. This variant includes a base tree; a standalone tree can
declare the banks directly. The first excerpt retains internal flash and
assigns the first 384 KiB of AXI SRAM to `KERNEL_RAM`:

<!-- example: witte_linum/dts/board.dts#kernel-banks -->
```dts
/include/ "zephyr.dts"

/* The STM32 bindings already use CPU physical addresses. */
&flash { ranges; };
&flash0 { ulmk,name = "KERNEL_FLASH"; };

/* Split AXI SRAM before giving the remaining block to userspace. */
&sram0 {
	ulmk,name = "KERNEL_RAM";
	reg = <0x24000000 0x60000>;
};
```

Inside the root `/ { ... };`, split off the last 256 bytes for boot markers
before exporting `SHARED_RAM`. `PERIPH` is an aperture, not a grant:

<!-- example: witte_linum/dts/board.dts#shared-reserved -->
```dts
	memory@24060000 {
		device_type = "memory";
		reg = <0x24060000 0x1ff00>;
		ulmk,name = "SHARED_RAM";
		ulmk,id = <0>;
		ulmk,kind = "ram";
	};

	reserved-memory {
		#address-cells = <1>;
		#size-cells = <1>;
		ranges;
		marker@2407ff00 {
			ulmk,name = "SDRAM_MARK";
			reg = <0x2407ff00 0x100>;
		};
	};

	aperture@40000000 {
		ulmk,name = "PERIPH";
		reg = <0x40000000 0x20000000>;
	};
```

Give each exported resource a unique stable `ulmk,id` and `ulmk,kind`.
Keep DMA1 and DMAMUX1 distinct even when adjacent. Mark optional resources
with `ulmk,requires-probe;`. Describe services under `/ulmk-devices`; keep
source paths in CMake and service selection in the application profile.
For a TC275 variant also review `bmhd.ld.in` and the boot header addresses.

With the copied sources in place, link **without programming**. Keep the same
shell for later steps. Each clean build replaces this variant's previous ELF.

```bash
build_variant() {
    python3 tools/dev.py build --board "$BOARD" --clean --no-components \
        --component "$1"
}
build_variant hello_world
OUT=../build/ulipe-arm-my_board
```

Compare `$OUT/generated/board.dtb`, `resources.ld`, `resources.c` and
`ulmk/resources.h` under `generated/` with the manual: verify bank ends,
resource IDs and each requested window. `generated/ulmk.ld` is the **output**;
never supply it as `memory.ld` or version it. Check `$OUT/ulmk.map` and the
ELF `ulmk` for entry point, load segments, vectors and stack bounds. For an
overlap fix the input ranges, not the generated file.

## 2. Reach the root on one core

Keep interrupts off and limit `ulmk_board_init()` to prerequisites such
as flash wait states, clocks and memory. It runs before `.data` copying
and `.bss` clearing: no initialized globals, syscalls or server creation.
For optional RAM, record the probe outside cleared memory and expose
readiness through `ulmk_board_ready_resources()`. In `board_init.c` invalidate
the previous boot's marker first. Set voltage and flash latency before raising
the clock. For this crystal, PLL1P = 25 MHz / 5 × 192 / 2 = 480 MHz; AHB
divides by two, APB by two again. Bound each readiness check and record the
failed stage in reserved RAM. This excerpt stops on a fatal clock error:

<!-- example: witte_linum/board_init.c#boot-clock -->
```c
	fault = clock_init_480mhz();
	if (fault != CLOCK_OK) {
		mark[1] = fault;
		__DSB();
		for (;;) {
			__WFI();
		}
	}
	periph_clocks();
```

Only after an SDRAM write/read probe succeeds set `mark[0]` to `SDRAM_MARK_OK`
and attempt the pixel clock. This hook reports only successful probes:

<!-- example: witte_linum/board_init.c#ready -->
```c
uint64_t ulmk_board_ready_resources(void)
{
	const volatile uint32_t *mark = (const volatile uint32_t *)ULMK_DT_SDRAM_MARK_BASE;
	uint64_t ready;

	if (*mark != SDRAM_MARK_OK) {
		return 0u;
	}
	ready = ULMK_BOARD_RESOURCE(SDRAM);
	if (LL_APB3_GRP1_IsEnabledClock(LL_APB3_GRP1_PERIPH_LTDC) &&
	    LL_RCC_PLL3_IsReady()) {
		ready |= ULMK_BOARD_RESOURCE(LTDC);
	}
	return ready;
}
```

Provide strong definitions for required hooks and gate optional ones by
configuration. Rebuild `hello_world`. **Before replacing firmware**, document
recovery and prepare a programmer for the actual chip that verifies and
resumes. Only on an authorized bench, break at `ulmk_root_thread` and inspect
`info` with the debugger. A failed SDRAM probe must leave no usable SDRAM
descriptor. If the root is never reached, inspect the reset vector and
`mark[1]` before attempting console diagnostics.

### From root to console

Use the existing `hello_world` root, not `main()`. It calls
`board_services_init(info)` without a device registry. Implement the console
IPC path in `board_console.c` and start its server from the root. Here is
the complete ordering in Linum's `board_services.c`:

<!-- example: witte_linum/board_services.c#services -->
```c
int board_services_start(const ulmk_boot_info_t *info)
{
	int rc;

	if (board_console_start(info) == ULMK_TID_INVALID) {
		return ULMK_ENOMEM;
	}
	rc = board_timer_init();
	if (rc != ULMK_OK) {
		return rc;
	}
	if (pinmux_init(0u) == ULMK_TID_INVALID || gpio_init(0u) == ULMK_TID_INVALID) {
		return ULMK_ENOMEM;
	}
	return board_leds_init();
}

void board_services_init(const ulmk_boot_info_t *info)
{
	if (board_services_start(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
}
```

Step through the return values before expecting `ulmk: hello from userspace`.
The root exits on a partial failure, even if the console started. On Linum
read RTT channel 0, not the early USART. TC275 uses ASCLIN0 and deliberately
has a silent kernel `printk` hook. A kernel message cannot verify user IPC.

## 3. Prove time and interrupt delivery

In `board_timer.c`, have the root request `ulmk_tick_start()` once. This
Arm port uses SysTick. For a board-owned tick implement `ulmk_board_tick_init`
and `ulmk_board_tick_ack` when `ULMK_ARCH_HAVE_BOARD_TICK` is selected.
On both kits, `board_timer_sleep_us()` rounds up to whole milliseconds
(minimum one) and uses `ulmk_sleep_ms()`. For example, 200 µs requests 1 ms,
not a 200 µs deadline. Tick granularity and scheduling also affect wakeup.
Starting the tick does not grant access to the measurement counter (STM0 on
TC275, TIM2 on Linum). `board_timer_init()` starts the tick even if mapping
fails. Use `board_timer_map_clock()` in an authorized reader without an
inherited map and `board_timer_sleep_us_checked()` to detect sleep errors.

Arm the event and block on a notification, never poll a counter. For a chip
with an interrupt matrix, select `ULMK_CONFIG_BOARD_IRQ_CTRL` and route on
bind through `ulmk_board_irq_connect`; undo it in `ulmk_board_irq_disconnect`.
Keep tick, inter-core and peripheral interrupts at one priority level.
Scheduling belongs at trap or interrupt exit.

## 4. Add one driver, then increase the load

Use a single root per image. This entire `components/board_blinky/CMakeLists.txt`
selects just `base`; `ulmk_start_base` starts the board services for the
device manager. Do not also call `board_services_init` on this path.

<!-- example: witte_linum/components/board_blinky/CMakeLists.txt -->
```cmake
ulmk_component_register(
    NAME         board_blinky
    ENABLED      OFF
    REQUIRES     ulmk_userspace_drivers
    SOURCES
        src/root_thread.c
    ROOT_THREAD
)
set_property(GLOBAL PROPERTY ULMK_DEVICES_board_blinky base)
```

Run `build_variant board_blinky`. On an authorized bench, check for the
banner **and** repeated green LD1 transitions (PG2, active low, 100 ms per
change). A single transition cannot establish tick delivery. If it stops,
check the tick source and the return of the checked sleep API.
Then follow the [ADC integration](../developer-guide/index.md) and run
`build_variant board_adc_scan` on a matching variant.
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

For a different converter, replace the hardware operations behind
`adc/_hardware.h`, update its DTS resource and bootstrap, and keep the
`ADC` class and `/dev/adc0` if the contract still holds. Drop the DMA
dependency for direct result IRQs. Do not force other controllers to use
the ADC startup sequence. Test an unavailable resource before the first
conversion and a timeout followed by a second read.

### Verify each port

Use the [port matrix](../reference/index.md#verify-each-port) to select
tests. Record build, mock and bench results separately: kit, image, wiring,
marker and recovery procedure. An empty I²C scan cannot prove a transfer;
test the input with a button press and external CAN with another node.
TC275 results do not establish Linum behavior.

Next: [Command and source reference](../reference/index.md).
