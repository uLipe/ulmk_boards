# AURIX TC275 Lite Kit — ulmk board support

Board support package (BSP) for the
[Infineon AURIX TC275 Lite Kit](https://www.infineon.com/KIT_AURIX_TC275_LITE)
(`KIT_AURIX_TC275_LITE`, SAK-TC275TP-64F200W).  Lives in the sibling
[`ulmk_boards`](../) tree and is consumed by the ulmk kernel via
`-DULMK_CHIP_DIR`.

**Drivers (current):** self-contained client/server modules under `drivers/`
(gpio, asclin, i2c, adc, can, pwm) using Infineon iLLD SFR/inlines as HAL,
plus **device-manager adapters** (`gpio_dm`, `adc_dm`, `can_dm`, `pwm_dm`)
registered through `board_devices`.  Board policy is `board_console`,
`board_leds`, `board_timer`, `board_services`.  Console is ASCLIN0 userspace
(USB VCOM).  **No kernel printk** — `ulmk_printk_char_out` is a no-op; use
`board_console_puts()` from apps.

The default BSP does **not** select a `root_thread`. Your application (or an ulmk
component such as `hello_world`) provides `ulmk_root_thread()` and calls
`board_services_init(info)` at startup.

## AMP profiles and mandatory silicon checks

Keep applications using this kit's LEDs, pinmux and device drivers under
`components/`. Hardware-specific multi-image profiles live under `amp/`.
The [dual ulmk profile](amp/dual_ulmk/README.md) builds an independent UP
kernel for CPU2, with its own root, stack, CSA pool, STM1 tick and DSPR2
inventory. CPU0 owns the board and CPU1 stays parked. The generic IPC and
stream examples remain in the sibling `ulmk_assymetric` checkout.

Always run the full silicon suite before AMP-specific hardware checks.
With sibling `ulmk` and `ulmk_apps`, the dev image and a TAS session
dedicated to this kit, from this directory:

```sh
scripts/hil-silicon-regression.sh --list
ULMK_HIL_SERIAL=/dev/ttyUSB1 scripts/hil-silicon-regression.sh
```

`--list` audits the inventory without flashing. The real run rebuilds and
**replaces application PFlash** for every UP and SMP gate. Verify the UART
first, or omit the variable for automatic selection of a single Lite Kit
VCOM. Keep OpenOCD and the UART free. A failed case makes the whole command
fail. The AMP gates exercise different images and do not replace this run.

### CPU0 context budget

`memory.ld` reserves **272 CSAs (17 KiB)** on CPU0. With 256 frames,
`silicon_pool_exhaust` UP ran out of contexts (`FCX=0`, class 3) while
24 yielding threads and the board services were live. A suspended syscall
can retain a whole call chain, not just the two frames of a new thread.
The extra 1 KiB comes from DSPR0, not the userspace heap in DSPR1. The
same test still creates 24 threads before exhaustion and checks recovery
of threads, endpoints and notifications. This is a measured configuration,
not a guaranteed thread limit for applications with deeper call chains.

## Architecture

```mermaid
flowchart TB
    subgraph app["Your application (userspace)"]
        RT["ulmk_root_thread()"]
        COMP["components / drivers"]
    end

    subgraph bsp["tc275_lite board policy"]
        BS["board_services_init"]
        CON["board_console"]
        TIM["board_timer"]
        LEDS["board_leds"]
    end

    subgraph drv["drivers/ autocontained"]
        GPIO["gpio"]
        ASCLIN["asclin"]
        PER["i2c adc can pwm"]
    end

    subgraph kern["ulmk kernel + arch/tricore"]
        IPC["IPC / scheduler / MPU"]
        SYS["syscall gateway"]
    end

    subgraph hw["TC275 Lite Kit"]
        USB["USB ASCLIN0 P14.0/P14.1"]
        STM["STM0 tick"]
        LED["LED1/2 P00.5/6"]
        PLL["SCU PLL 200 MHz"]
    end

    RT --> BS
    BS --> CON
    BS --> TIM
    BS --> GPIO
    BS --> LEDS
    CON --> ASCLIN
    LEDS --> GPIO
    COMP -->|"optional *_init"| PER
    COMP --> SYS
    ASCLIN --> IPC
    GPIO --> IPC
    PER --> IPC
    SYS --> IPC
    ASCLIN --> USB
    TIM --> STM
    GPIO --> LED
    PLL -.->|"ulmk_board_init"| hw
```

| Layer | Responsibility |
|-------|----------------|
| `board_init.c` | CPU0: iLLD WDT EndInit + PLL + CLC enable for BSP peripherals |
| `board_console.c` | Kit wiring: ASCLIN0 + P14.0/1 + RAM log |
| `board_timer.c` | STM0 + `board_timer_sleep_us()` |
| `board_leds.c` | LED1/2 active-low on top of `gpio` |
| `drivers/<name>/` | Public API + client + server; iLLD HAL; pin args in `*_init` |
| `deps/illd_tc2x/` | Infineon [iLLD TC2x V1.22.0](https://github.com/Infineon/illd_release_tc2x) (IFASLL) |

**Cores:** default builds are UP on **CPU0**.  SMP across CPU0/CPU1/CPU2 is
supported with `--enable-smp` — see the SMP HIL section below.

**TriCore ISA:** TC275 CPU0 is **TC1.6E (1.6.1)** with **112 KB** DSPR
(`0x70000000`–`0x7001BFFF`).  Do not use the 120 KB / 240 KB figures from
CPU1/CPU2 or from TC3xx (1.6.2) boards — past `0x7001C000` is reserved and
raises Class 4.  QEMU `qemu_tc3xx` remains the 1.6.2 CI target; this BSP is
the silicon 1.6.1 path.

[`dts/board.dts`](dts/board.dts) supplies the linker banks and root inventory.
The historical `KERNEL_FLASH_NC` name denotes the load alias at `0x80000000`;
the BMHD and entry point keep their execution addresses at `0xA0000000` and
`0xA0000020`. The 24 KiB reservations on CPU1 and CPU2 are kernel-only.
`silicon_mem_grant` maps the 32 KiB LMU at `0x90000000` and checks both ends
before testing anonymous grants. Its `0xB0000000` alias is not a second export.
`silicon_cap_neg` checks that an ASCLIN0-only driver can read its own
registers, cannot map or receive P00 by grant, and faults on a direct
read of P00.OUT after a context switch. A second driver with the P00 ID
reads from a granted mapping, then faults on the same read after revoke.
That reader runs on CPU1 in SMP builds.

### Infineon iLLD (`deps/`)

```bash
cd deps
git clone --depth 1 --branch V1.22.0 \
  https://github.com/Infineon/illd_release_tc2x.git illd_tc2x
cd illd_tc2x && git sparse-checkout init --cone
git sparse-checkout set src/TC27D \
  examples/BaseFramework_TC27D/0_Src/AppSw/CpuGeneric/Config \
  IFASLL202501.pdf README.md
```

`board_init` uses **header-only** iLLD WDT inlines (`IfxScuWdt_*Inline`) and
enables peripheral CLC (ASCLIN0, STM0, I2C0, VADC, CAN, GTM) under EndInit.
`IfxScuCcu.c` / full `IfxPort.c` / `IfxAsclin.c` are **not** linked into
userspace: those call `mfcr` via EndInit helpers and trap at `ULMK_PRIV_DRIVER`.
Driver servers use iLLD **SFR types + IFX_INLINE** APIs after `ulmk_mem_map`.
License: IFASLL (see `deps/illd_tc2x/IFASLL202501.pdf`); board MIT sources stay separate.

### MMIO ownership

`dts/board.dts` assigns one ID per device, not one for the `PERIPH`
aperture. The BSP checks module clocks before publishing probed IDs.
Each hardware server receives `ULMK_CAP_MAP_PERIPH` and its device bit at
creation, then maps the whole block in its own thread. Only IRQ consumers
also receive `ULMK_CAP_IRQ`. SRC, INT, CPU control and STM2 remain private
to the kernel; passing an SRC address to `ulmk_irq_bind_hw` needs no SRC map.

- Pinmux maps supported PORTs on demand. GPIO, ASCLIN, CAN, I2C and PWM use
  IPC for pad configuration and digital I/O, including CAN's transceiver enable.
- GPIO maps only `SCU_ERU` (ID 23). The console front end and device-manager
  adapters are IPC clients without MMIO capabilities.
- `board_timer_start` maps `STM0` (ID 21) read-only for the root. A thread
  with explicit capabilities that reads `board_timer_now_ticks()` needs
  `ULMK_BOARD_RESOURCE(STM0)` and its own `board_timer_map_clock()` call.
  Sleep needs neither. `silicon_irq_stress` skips tick startup and maps STM0
  read/write instead. `STM1` (ID 22) is available only on UP; CPU1 owns it
  on SMP.

### Using extra peripherals from an app

```c
#include <i2c.h>
#include <adc.h>
#include <can.h>
#include <pwm.h>

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	i2c_pins_t i2c_pins = { /* SCL/SDA port/pin/alt from your schematic */ };
	adc_channel_t pot = { .group = 0, .channel = 0 };

	board_services_init(info);	/* console + timer + gpio + leds */
	(void)i2c_init(0, &i2c_pins, 100000u);
	(void)adc_init();
	(void)adc_config(&pot);
	/* can_init / pwm_init similarly — pins chosen by the app */
}
```

## Directory layout

```
tc275_lite/
  board.cmake / board_config.h / memory.ld / bmhd.*
  board_init.c / board_services.*
  board_console.* / board_timer.*
  components/              board-local demos (board_blinky, *_dm, smp_*, …)
  board_devices.*          register DM paths (/dev/gpio0, /dev/adc0, …)
  deps/                    Ifx_Cfg.h, illd.cmake, illd_tc2x/ (IFASLL)
  drivers/asclin/          ASCLIN UART (polled 8N1)
  drivers/adc/             VADC queued conversion (AN0 pot = G0CH0)
  drivers/*_dm/            ulmk_device_manager adapters over legacy clients
  openocd/                 TAS configs + aurix-openocd patch series (upstream PR)
  scripts/                 flash.sh, hil-boot-check.sh, hil-silicon-*.sh, …
```

## Build (ulmk dev container)

From the **ulmk** repository:

```bash
python3 tools/dev.py

# inside container — enable a component that provides ulmk_root_thread()
python3 tools/dev.py components enable hello_world

python3 tools/dev.py build --board /workspace/../ulmk_boards/tc275_lite \
    --no-components --component hello_world
```

On the host (paths relative to your checkout):

```bash
python3 tools/dev.py build \
    --board ../ulmk_boards/tc275_lite \
    --no-components --component hello_world
```

IPC demo from sibling `ulmk_apps` (alternative image, own ROOT_THREAD):

```bash
python3 tools/dev.py build \
    --board ../ulmk_boards/tc275_lite \
    --no-components --component ping_pong
```

Artifact: `build/ulipe-tricore-tc275_lite/ulmk` (exact subdir name follows the
board directory basename).

## Flash and debug

**Recommended:** use the host install script (handles FTDI, OpenOCD, toolchain):

```bash
cd ulmk_boards/tc275_lite/scripts
./install-host-tools.sh \
  --ftdi-archive ~/Downloads/libftd2xx-linux-x86_64-*.tgz \
  --tas-archive ~/Downloads/DAS_8.3.0_linux_x64.deb
source ~/.local/aurix/env.sh
./start-tas.sh
./flash.sh /path/to/ulmk.elf
```

Full guide: [scripts/README-openocd.md](scripts/README-openocd.md).

Open a serial terminal on the **USB COM port** (115200 8N1) to see
`board_console_puts()` output from userspace — not kernel `ulmk_printk()`.

## Roadmap

| Phase | Status |
|-------|--------|
| 0–1 | PLL, BMHD, STM0, ASCLIN0 console — done |
| 2 | GPIO (LEDs, button) — done; ADC pot (VADC G0CH0) — done |
| 3 | CAN0 (TLE9251) — MultiCAN loopback + IRQ RX — done |
| 4 | I2C0 master + `board_i2c_scanner` — done |

`board_services_init()` starts console + timer + gpio + leds.
Apps call `i2c_init(n, bitrate)` / `adc_init(0)` / `can_init(n, bitrate, loopback)` /
`pwm_init(0)` when needed.  Pin alt functions live in `board_config.h` and are
applied by each driver via the public **pinmux** driver (`pinmux_init` /
`pinmux_config`); apps do not pass alt numbers.


Board-local demos live under `components/` (scanned via `ULMK_CHIP_DIR`):

### Blinky + shell

```bash
python3 tools/dev.py build --board ../ulmk_boards/tc275_lite \
  --no-components --component board_blinky
```

USB serial 115200 8N1: commands `help`, `status`, `led1 on|off`, `led2 on|off`.

### ADC potentiometer

```bash
python3 tools/dev.py build --board ../ulmk_boards/tc275_lite \
  --no-components --component board_adc_pot
../ulmk_boards/tc275_lite/scripts/flash.sh ../build/ulipe-tricore-tc275_lite/ulmk
```

Console prints `pot raw=…  V=x.xxx V` at 5 Hz while you turn the pot (AN0).

### CAN loopback (TLE9251 pins)

```bash
python3 tools/dev.py build --board ../ulmk_boards/tc275_lite \
  --no-components --component board_can_loopback
../ulmk_boards/tc275_lite/scripts/flash.sh ../build/ulipe-tricore-tc275_lite/ulmk
```

Internal MultiCAN loopback: **Node0 TX → Node1 RX** with both nodes in LBM
(Infineon MULTICAN_1 pattern).  Pins **P20.8 / P20.7** (TLE9251) and **P20.6
#NEN** (driven low) stay muxed for a later real-bus run with `loopback=0`.
Console prints TX + RX echo at 5 Hz (`id=0x321`).

### I2C scanner (P15.4 / P15.5)

```bash
python3 tools/dev.py build --board ../ulmk_boards/tc275_lite \
  --no-components --component board_i2c_scanner
../ulmk_boards/tc275_lite/scripts/flash.sh ../build/ulipe-tricore-tc275_lite/ulmk
```

Zephyr-style 7-bit scan on **I2C0** (`P15.4` SCL / `P15.5` SDA, 100 kbit/s).
Console prints a hex grid (`--` = NACK, address = ACK, `TO` = timeout).
Needs pull-ups on the bus (typical on Shield2Go / sensor modules).

### PWM LED fade

```bash
python3 tools/dev.py build --board ../ulmk_boards/tc275_lite \
  --no-components --component board_pwm_led
```

### GPIO button poll → toggle LEDs

```bash
python3 tools/dev.py build --board ../ulmk_boards/tc275_lite \
  --no-components --component gpio_led_notify
```

Polls Button1 (**P00.7**, no ERU REQ) via `gpio_get()` + `board_timer_sleep_us()`.
On press, toggles LED1/LED2 (one on, the other off).

`gpio_subscribe()` is separate: pins with an **SCU ERU** REQ (e.g. **P00.4** /
REQ7, channel 2) get edge IRQs via the GPIO server (`SRC_SCUERU0` / EIFR).

### Device-manager demos (`*_dm`)

Same kit behaviour as the legacy demos, but clients talk
`ulmk_open` / `ulmk_read` / `ulmk_write` / `ulmk_ioctl` on `/dev/*` after
`board_devices_register_*` from the root thread:

| Component | Path(s) |
|-----------|---------|
| `board_adc_pot_dm` | `/dev/adc0` |
| `board_pwm_led_dm` | `/dev/pwm0` |
| `board_can_loopback_dm` | `/dev/can0` |
| `gpio_led_notify_dm` | `/dev/gpio0` |

Class contracts come from `ulmk_apps/ulmk_device_classes`.

## Hardware notes

- **MPU:** 16 data ranges and 8 code ranges on each core
  ([TC27x-D UM §5.8.3](https://www.infineon.com/assets/row/public/documents/10/44/infineon-tc27x-d-step-usermanual-en.pdf)).
  Lazy windows wrap from DPR15 to `ULMK_ARCH_MPU_USER_DPR_BASE`; the
  `silicon_mem_grant` case `rotate_64` exercises repeated rotations.
- **Crystal:** 20 MHz → **200 MHz** CPU (`ULMK_BOARD_FCPU_HZ`); STM @ **100 MHz** (`ULMK_BOARD_FSTM_HZ`).
- **Console:** ASCLIN0 on **P14.0** (TX) / **P14.1** (RX), 115200 8N1.  `ULMK_BOARD_FA_HZ`
  must match Baud2 (`fMAX / BAUD2DIV` = 200 MHz with the iLLD 200 MHz CCU profile).
  Host path: `/dev/ttyUSB0` (IFX DAS Lite Kit VCOM).
- **Timer:** STM0 base `0xF0000000` (TC27D), SR0 @ SRC `0xF0038490`, SRE bit 10, SRPN 2.
- **BMHD0:** VMA `0xA0000000` (BootROM view), LMA `0x80000000`; `_start` at
  `0xA0000020`.  CRC must match STAD — see `bmhd.c` / `bmhd.ld.in`.

## Cert set (with sibling ulmk_apps)

| Component | Script |
|-----------|--------|
| `silicon_baseline` | `scripts/hil-baseline-check.sh` |
| `silicon_e2e` | `scripts/hil-silicon-e2e.sh` |
| `silicon_unit` | `scripts/hil-silicon-unit.sh` |
| `silicon_cap_neg` | `scripts/hil-silicon-cap-neg.sh` |
| `silicon_mem_grant` | `scripts/hil-silicon-mem-grant.sh` |
| `silicon_fault_policy` | `scripts/hil-silicon-fault-policy.sh` |
| `silicon_pool_exhaust` | `scripts/hil-silicon-pool-exhaust.sh` |
| `silicon_destroy_waiters` | `scripts/hil-silicon-destroy-waiters.sh` |
| `silicon_kill_rendezvous` | `scripts/hil-silicon-kill-rendezvous.sh` |
| `silicon_ipc_pi` | `scripts/hil-silicon-ipc-pi.sh` |
| `silicon_recv_or_notif_race` | `scripts/hil-silicon-recv-or-notif-race.sh` |
| `silicon_irq_stress` | `scripts/hil-silicon-irq-stress.sh` |
| `silicon_stress` | `scripts/hil-silicon-stress.sh` |
| `silicon_wcet` | `scripts/hil-silicon-wcet.sh` |
| `silicon_device_manager` | `scripts/hil-silicon-device-manager.sh` |
| `silicon_smp_smoke` | `scripts/hil-silicon-smp-smoke.sh` (needs `--enable-smp`) |
| `board_blinky` | `scripts/hil-board-blinky.sh` |

Order: baseline → e2e → unit → edge/fault suites → lifecycle/IRQ suites →
stress → wcet → device_manager → smp_smoke.  Blinky is the BSP demo (not a
cert gate).  Expect `SILICON_*: PASS` in the RAM log; blinky smoke looks for
`led1=`.

SMP HIL (CPU0+CPU1+CPU2):

```bash
python3 tools/dev.py build --board ../ulmk_boards/tc275_lite --clean \
  --enable-smp --no-components --component silicon_smp_smoke
bash ../ulmk_boards/tc275_lite/scripts/hil-silicon-smp-smoke.sh \
  ../build/ulipe-tricore-tc275_lite/ulmk
```

```bash
# Three hello threads (one per core)
python3 tools/dev.py build --board ../ulmk_boards/tc275_lite --clean \
  --enable-smp --no-components --component smp_console_3cpu
ULMK_HIL_SERIAL=/dev/ttyUSB1 \
  ../ulmk_boards/tc275_lite/scripts/hil-serial-capture.sh \
  ../build/ulipe-tricore-tc275_lite/ulmk 'on CPU0|on CPU1|on CPU2' 20

# TPS pot → complementary LED PWM via CPU2 server
python3 tools/dev.py build --board ../ulmk_boards/tc275_lite --clean \
  --enable-smp --no-components --component smp_tps_pwm
ULMK_HIL_SERIAL=/dev/ttyUSB1 \
  ../ulmk_boards/tc275_lite/scripts/hil-serial-capture.sh \
  ../build/ulipe-tricore-tc275_lite/ulmk 'CPU2 servo|CPU0 req|CPU1 req' 25
```

```bash
python3 tools/dev.py build --board ../ulmk_boards/tc275_lite \
  --no-components --component silicon_unit
bash ../ulmk_boards/tc275_lite/scripts/hil-silicon-unit.sh \
  ../build/ulipe-tricore-tc275_lite/ulmk
```

Oracle: RAM console log via JTAG (`g_ulmk_console_log`) for HIL scripts that cannot
own the serial port; live console is `/dev/ttyUSB0` @ 115200 8N1 (ASCLIN0).

## Release syscall benchmark

From the sibling `ulmk` checkout, with DAS running and the kit VCOM free:

```bash
ULMK_HIL_SERIAL=/dev/ttyUSB1 python3 tools/hil/syscall_bench.py \
  ../build/tc275-baseline --capture
```

Select the actual kit port, preferably by `/dev/serial/by-id/`. This **flashes
four images** (UP and SMP, each with router instrumentation on and off).
Use a new directory for each run. The runner uses GNU `size` for ELF section
sizes. Keep `benchmark.json`, `benchmark.md`, ELFs and build/UART logs together.
To regenerate a candidate report offline:

```bash
python3 tools/hil/syscall_bench.py ../build/tc275-candidate \
  --baseline ../build/tc275-baseline/benchmark.json
```

`syscall_bench` is separate from the `silicon_wcet` smoke test. CCNT measures
the instrumented router; STM0 measures elapsed caller time, including blocking,
in a separate uninstrumented build. The counter pair is a reference, not
subtracted. Repeated cases discard one warmup and retain 128 samples. Three
IRQ setup calls consume resources and run once per boot; do not infer a tail
latency for them. Observed maxima are not WCET bounds.

## References

- [TC275 Lite Kit user manual](https://www.infineon.com/assets/row/public/documents/10/44/infineon-aurix-tc275-lite-kit-usermanual-en.pdf)
- ulmk: `docs/application_development_guide.md`, `docs/linker_spec.md` §9
