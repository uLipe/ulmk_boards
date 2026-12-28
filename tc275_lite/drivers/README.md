# TC275 Lite drivers: from the root thread to a peripheral

[![Leia esta documentação em Português (Brasil)](../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

[All boards](../../README.md) · [First project](../README.md) · [Example projects](../components/README.md) · [HIL](../scripts/README.md)

## Start the services your application needs

The kernel starts `ulmk_root_thread`, not `main`. In that thread call
[board_services_init](../board_services.c) once. It starts pinmux, the
ASCLIN0 console, clock access and the tick, then GPIO and the LEDs.
Start optional hardware servers **from the root**, before their clients
run. A server must not spawn another driver while handling a request.

This single-shot root starts I2C0 and prints one potentiometer sample.
Use it in place of a component's root, never alongside a second root.

```c
#include <stdint.h>
#include <ulmk/microkernel.h>
#include <adc.h>
#include <i2c.h>
#include "board_config.h"
#include "board_console.h"
#include "board_services.h"

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	uint16_t raw;
	int rc;

	board_services_init(info);
	if (i2c_init(0u, ULMK_BOARD_I2C0_BITRATE_HZ) == ULMK_TID_INVALID) {
		board_console_puts("i2c_init failed\r\n");
		ulmk_thread_exit();
	}
	if (adc_init(0u) == ULMK_TID_INVALID) {
		board_console_puts("adc_init failed\r\n");
		ulmk_thread_exit();
	}
	rc = adc_config(0u);
	if (rc == ULMK_OK) {
		rc = adc_read(0u, &raw);
	}
	if (rc == ULMK_OK) {
		board_console_printf("pot raw=%u\r\n", (uint32_t)raw);
	} else {
		board_console_printf("ADC channel 0 failed rc=%d\r\n", rc);
	}
	ulmk_thread_exit();
}
```

- [I2C](i2c/include/i2c.h): `i2c_init(uint8_t n, uint32_t bitrate_hz)`
  takes no pin structure. Use the board's 100000 Hz value. The
  [server](i2c/src/server.c) stores the rate; [early setup](../board_init.c)
  programs CLC1, FDIV (`INC=1`, `DEC=499`) and PISEL. Changing the
  argument alone does not retime the bus. Try the [scanner](../components/board_i2c_scanner/src/root_thread.c)
  to exercise `i2c_probe()`; a valid thread ID does not prove a slave replied.
- [ADC](adc/include/adc.h): `adc_init(uint8_t n)` selects module 0.
  The zero in `adc_config(0u)` and `adc_read(0u, &raw)` selects logical
  channel 0. The [client](adc/src/client.c) translates it to group 0,
  channel 0. Check the status before reading the output.
- [CAN](can/include/can.h): `can_init(0u, 500000u, 1)` selects loopback.
  [PWM](pwm/include/pwm.h): `pwm_init(0u)` starts one GTM server for
  channels 0 and 1. Check the returned server TID, then check each
  operation separately. For portable clients, use the [device path tutorial](../components/README.md#compare-the-same-peripheral-through-a-device-path).

## Follow a CAN receive request

![An application calls an IPC client; the driver server accesses the controller, receives an IRQ notification and replies to the client](../../docs/assets/diagrams/driver.en.png)

[Draw.io source](../../docs/assets/diagrams/driver.en.drawio)

1. The [application](../components/board_can_loopback/src/root_thread.c)
   calls `can_recv()`. The [client](can/src/client.c) sends `CAN_MSG_RECV`
   to the instance endpoint. It never accesses registers.
2. The [server](can/src/server.c) maps MultiCAN in its own thread. If
   `NEWDAT` is clear it acknowledges the IRQ and waits for the RX
   notification bound by `can_init()`. A pending frame needs no wait.
3. The server reads the frame and replies over IPC. The client unpacks
   the result. The application prints it through [board_console](../board_console.c),
   another IPC client of [ASCLIN](asclin/src/server.c), which uses TX/RX
   interrupts. The RAM log is `g_ulmk_console_log`.

## Assign access by device

[board.dts](../dts/board.dts) gives devices separate IDs, not a grant
over the entire `PERIPH` range. After `.bss` clearing the BSP checks
module clocks before publishing probed resources. Give hardware servers
`ULMK_CAP_MAP_PERIPH` and their device bit at creation. They map the
whole device block themselves. Only IRQ consumers need `ULMK_CAP_IRQ`.

| Owner | Access in the regular BSP |
|---|---|
| [Pinmux](pinmux/src/server.c) | Maps supported PORTs on demand. GPIO, ASCLIN, CAN, I2C and PWM request pad operations by IPC, including the CAN enable pin. |
| [GPIO](gpio/src/server.c) | Maps only `SCU_ERU` (23), not the watchdog or PLL. |
| Console front end and [device adapters](../board_devices.c) | No MMIO capabilities. |
| Kernel | SRC, INT, CPU control and STM2 stay private. `ulmk_irq_bind_hw()` accepts an SRC address without a userspace SRC mapping. The [dual profile](../amp/dual_ulmk/README.md) has a different inventory. |

[board_timer_start](../board_timer.c) maps STM0 (21) read-only for the
root and starts the tick. Another thread with explicit capabilities needs
peripheral mapping rights, `ULMK_BOARD_RESOURCE(STM0)` and a successful
`board_timer_map_clock()` before `board_timer_now_ticks()`. Sleeping needs
none of these: `board_timer_sleep_us()` rounds up to whole milliseconds,
minimum one, and calls `ulmk_sleep_ms()`. `silicon_irq_stress` skips the
tick and uses STM0 read/write instead. STM1 (22) is available to UP
applications only; in SMP it belongs to CPU1.

## Hardware reference

| Item | Constraint |
|---|---|
| CPU0 | TC1.6E (1.6.1), unlike `qemu_tc3xx` (1.6.2). DSPR0 is **112 KiB**, `0x70000000`–`0x7001BFFF`. `0x7001C000` starts reserved space (class 4). Do not size it as 120 or 240 KiB. |
| [Clocks and wiring](../board_config.h) | 20 MHz crystal, CPU 200 MHz, STM and GTM 100 MHz. ASCLIN0 TX P14.0 / RX P14.1 uses `ULMK_BOARD_FA_HZ` = Baud2 = `fMAX / BAUD2DIV` = 200 MHz, not the bus clock. |
| Tick | STM0 base `0xF0000000`, CMP0/SR0 at SRC `0xF0038490`, SRE bit 10, SRPN 2. |
| Boot | [BMHD0](../bmhd.c) executes from the view at `0xA0000000`, loads at `0x80000000` (`KERNEL_FLASH_NC`, historical name). [Layout](../bmhd.ld.in) must keep `_start` at STAD `0xA0000020`; [CRC](../tools/gen_bmhd_crc.py) must match. |
| Data | Low 24 KiB on each secondary reserved for kernel use. `USER_HEAP` is 64 KiB in DSPR1 at `0x60008000` (24). Shared LMU is 32 KiB at `0x90000000`; alias `0xB0000000` is not another bank. |
| MPU | 16 data and 8 code ranges per core ([TC27x-D manual §5.8.3](https://www.infineon.com/assets/row/public/documents/10/44/infineon-tc27x-d-step-usermanual-en.pdf)). Lazy windows rotate from DPR15 back to `ULMK_ARCH_MPU_USER_DPR_BASE`. |

### Why CPU0 reserves 272 contexts

Each context save area (CSA) is 64 bytes. With 256 frames,
`silicon_pool_exhaust` UP hit `FCX=0` (class 3) with 24 yielding threads
plus board services. A suspended syscall can retain an entire call chain,
not just the two initial frames. [memory.ld](../memory.ld) now reserves
272 frames (17 KiB) on CPU0 and 128 on each secondary. The extra 1 KiB
comes from DSPR0, not the heap. The test still reaches 24 threads before
exhaustion and checks thread, endpoint and notification recovery. This
measurement is not a limit for applications with different call depths.
