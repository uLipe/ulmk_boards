# TC275 Lite hardware checks: UART, RAM logs and benchmarks

[![Leia esta documentação em Português (Brasil)](../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

[All boards](../../README.md) · [First project](../README.md) · [Host tools](README-openocd.md) · [CAN tutorial](../../docs/en/user-guide/index.md)

## Pick the evidence you need

| Question | Procedure |
|---|---|
| Does the complete silicon suite pass? | Run the UP/SMP inventory below. It checks **UART**, not JTAG. |
| Did one image reach its root and print a verdict? | Use the boot or RAM-log script with the matching ELF. |
| Did a peripheral work? | Capture the board component and check the physical result. A banner only proves startup. |
| Did latency change? | Compare release captures, separate from the `silicon_wcet` smoke test. |

Use sibling `ulmk`, `ulmk_apps`, `ulmk_boards` and `ulmk_userspace_drivers` checkouts, the ulmk
dev image, [iLLD](../deps/README.md) and [TAS](README-openocd.md).
Host UART captures require Python 3 with pySerial. Keep `fuser`, `flock`
and `pgrep` available. Run the commands below from **`ulmk`** on the host.

**Except for inventory listing and offline reporting, assume these procedures
can replace application PFlash.** Reserve one kit and TAS session. Close
OpenOCD and UART clients first. The scripts refuse a busy session and stop
only children they launched. Identify the kit's VCOM
before setting the example path, preferably using `/dev/serial/by-id/`.

```bash
BOARD="$(realpath ../ulmk_boards/tc275_lite)"
ELF="$PWD/../build/ulipe-tricore-tc275_lite/ulmk"
export ULMK_HIL_SERIAL=/dev/ttyUSB1
```

## Run the complete silicon inventory

```bash
"$BOARD/scripts/hil-silicon-regression.sh" --list
```

This checks the `ulmk_apps/silicon` inventory without building or touching
hardware. The [runner](hil-silicon-regression.sh) defines the order and
includes new cases automatically. The reference set has 15 UP and 17 SMP
cases. `silicon_smp_ipc` and `silicon_smp_smoke` run only in SMP.

After checking the inventory, start the real run:

```bash
"$BOARD/scripts/hil-silicon-regression.sh"
```

The runner can select a single Lite Kit VCOM automatically if
`ULMK_HIL_SERIAL` is unset. It locks the board directory, checks that
OpenOCD and the UART are idle, rebuilds each component cleanly, checks
the ELF and CMake mode/component/WCET flags, then flashes and waits up to
20 s for `<UPPERCASE_COMPONENT>: PASS` at 115200. Only `silicon_wcet`
enables router instrumentation. Capture and flash inherit the same lock
until the runner exits. Exit `0` means all passed, `1` reports failed cases,
`2` indicates setup or inventory errors. **Require a full pass before
[AMP captures](../amp/README.md)**; those use different images.

## Isolate one case

Use this helper for the remaining examples. It builds only. Keep the
`&&` so a failed build cannot flash a stale ELF.

```bash
build_one() {
  local app=$1
  shift
  python3 tools/dev.py build --board "$BOARD" --clean \
    --no-components --component "$app" "$@"
}
build_one silicon_unit && "$BOARD/scripts/hil-silicon-unit.sh" "$ELF"
build_one silicon_smp_smoke --enable-smp &&
  "$BOARD/scripts/hil-silicon-smp-smoke.sh" "$ELF"
```

The individual scripts use `g_ulmk_console_log` over JTAG. For example,
`silicon_unit` expects `SILICON_UNIT: PASS`. [hil-config.sh](hil-config.sh)
locates the kernel helpers (`ULMK_ROOT` can override the location) and
sets the default GDB port to 3333. Use an absolute ELF path for Docker mounts.

| Focus | Individual scripts |
|---|---|
| Root breakpoint and console | [baseline](hil-baseline-check.sh), [e2e](hil-silicon-e2e.sh), [unit](hil-silicon-unit.sh) |
| Permissions and faults | [cap_neg](hil-silicon-cap-neg.sh), [mem_grant](hil-silicon-mem-grant.sh), [fault_policy](hil-silicon-fault-policy.sh) |
| Object lifetime | [pool_exhaust](hil-silicon-pool-exhaust.sh), [destroy_waiters](hil-silicon-destroy-waiters.sh), [kill_rendezvous](hil-silicon-kill-rendezvous.sh) |
| IPC and interrupts | [ipc_pi](hil-silicon-ipc-pi.sh), [recv_or_notif_race](hil-silicon-recv-or-notif-race.sh), [irq_stress](hil-silicon-irq-stress.sh) |
| Load and services | [stress](hil-silicon-stress.sh), [wcet](hil-silicon-wcet.sh), [device_manager](hil-silicon-device-manager.sh), [smp_smoke](hil-silicon-smp-smoke.sh) |

`silicon_device_manager` uses the optional generic protocol and its own simulated
servers in a separate image. A pass is not a peripheral or BSP integration test.

For `silicon_smp_ipc` use the UART runner; there is no matching RAM-log
wrapper. `silicon_mem_grant` checks both ends of the 32 KiB LMU, anonymous
grants and repeated MPU rotations (`rotate_64`). `silicon_cap_neg` checks
that an ASCLIN0-only driver can read its registers but cannot map or receive
P00 and faults reading P00.OUT after a context switch. A reader with the
P00 ID can read a granted mapping, then faults after revocation; it runs on
CPU1 in SMP. See the [resource map](../drivers/README.md#hardware-reference).

For debugger maintenance, [boot-check](hil-boot-check.sh) flashes and
breaks at `ulmk_root_thread`; [step-test](hil-step-test.sh) uses the same
programmed image to step from `ulmk_kern_main`:

```bash
build_one silicon_baseline && "$BOARD/scripts/hil-boot-check.sh" "$ELF" &&
  "$BOARD/scripts/hil-step-test.sh" "$ELF"
```

## Capture board components

[hil-serial-capture.sh](hil-serial-capture.sh) flashes the ELF itself.
The UART window starts **after** `flash + start — done`. Zero bytes
after release is a failure; check the port, baud and boot. A pattern with
`|` matches any alternative, so inspect the rest of the output too.

```bash
CAP="$BOARD/scripts/hil-serial-capture.sh"
build_one board_can_loopback && "$CAP" "$ELF" 'rx id=0x321' 15
build_one board_adc_pot && "$CAP" "$ELF" 'pot raw=' 15
build_one board_pwm_led && "$CAP" "$ELF" 'PWM|fade|duty' 15
build_one board_blinky && "$BOARD/scripts/hil-board-blinky.sh" "$ELF"
build_one board_i2c_scanner && "$BOARD/scripts/hil-board-i2c-scanner.sh" "$ELF"
build_one board_irq_attach_blinky && "$BOARD/scripts/hil-board-irq-attach-blinky.sh" "$ELF"
build_one gpio_led_notify && "$BOARD/scripts/flash.sh" "$ELF"
```

The [blinky script](hil-board-blinky.sh) checks its RAM welcome message,
not the interactive `status` reply. The [scanner](hil-board-i2c-scanner.sh)
accepts `found 0 device(s)` and allows 60 s. The [attach check](hil-board-irq-attach-blinky.sh)
is UP only. Press Button1 manually for GPIO. Repeat the compatible
components with `--enable-smp` after driver or clock changes. For the
[three SMP demos](../components/README.md#one-kernel-on-three-cores):

```bash
build_one smp_can_demo --enable-smp && "$CAP" "$ELF" 'CPU1 decoded seq' 20
build_one smp_console_3cpu --enable-smp && "$CAP" "$ELF" 'on CPU0|on CPU1|on CPU2' 20
build_one smp_tps_pwm --enable-smp && "$CAP" "$ELF" 'CPU2 servo|CPU0 req|CPU1 req' 25
```

## Compare release syscall latency

With GNU `size` installed, use a fresh directory per capture. Each
`--capture` run flashes **four** [benchmark](../components/syscall_bench/src/root_thread.c)
images: UP and SMP, each with router instrumentation on and off.

```bash
python3 tools/hil/syscall_bench.py ../build/tc275-baseline --capture
```

Repeat with `../build/tc275-candidate` on the candidate revision. Keep
`benchmark.json`, `benchmark.md`, ELFs and build/UART logs together.
Regenerate the comparison offline without `--capture`:

```bash
python3 tools/hil/syscall_bench.py ../build/tc275-candidate \
  --baseline ../build/tc275-baseline/benchmark.json
```

CCNT measures the instrumented router; STM0 measures caller time including
blocking in a separate build. The counter pair is a reference, not a
deduction. Repeated cases discard one warmup and retain 128 samples.
Three resource-consuming IRQ setup calls run once per boot: they have no
tail distribution. Observed maxima are not WCET bounds.
