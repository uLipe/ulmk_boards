# TC275 Lite OpenOCD: select cores and preserve reset evidence

[![Leia esta documentação em Português (Brasil)](../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

[All boards](../../README.md) · [First project](../README.md) · [Host tutorial](../scripts/README-openocd.md) · [Patch series](patches/README.md)

## Choose a target table

The firmware decides which CPUs run. The OpenOCD configuration decides
which ones the debugger examines. Reading a shared RAM log on CPU0
does not require polling every core of an SMP image.

| Configuration | When to use it |
|---|---|
| `tc275_lite_hil.cfg` | CPU0 only. Used by `flash.sh`, default `debug.sh` and RAM-log HIL, including SMP smoke. |
| `tc275_lite_hil_smp.cfg` | CPU0 plus CPU1 and CPU2 with `-defer-examine`. Use when you need a secondary. The smoke script accepts `ULMK_HIL_OCD_CFG_SMP` for an explicit override. |
| `tc275_lite.cfg` | All three targets via `tc27x.cfg`, without deferred examination. |
| `tc275_lite_hotattach.cfg` | Post-mortem reads without asserting `/PORST`. Never for flashing. |

The patched TAS interface uses one connection with separate core IDs.
Bank `pflash0` belongs to CPU0: 4 MiB at `0x80000000`. Hardware
breakpoints are mandatory because GDB cannot patch instructions in PFlash.

## Examine a secondary

Use an exclusive [TAS session](../scripts/README-openocd.md) with no
`debug.sh` running. From `ulmk_boards/tc275_lite` on the host:

```bash
source ~/.local/aurix/env.sh
"$ULMK_AURIX_PREFIX/bin/openocd" \
  -s "$ULMK_AURIX_PREFIX/share/openocd/scripts" \
  -s "$PWD/openocd" -f "$PWD/openocd/tc275_lite_hil_smp.cfg"
```

Normal connection can reset the kit. In GDB, connect to the port
reported by OpenOCD, then use the monitor to select a target:

```gdb
monitor targets tc27x.cpu1
monitor halt
monitor targets
```

Substitute `tc27x.cpu2` for CPU2. Halting a core can stall its IPC
peers. Resume the halted target before disconnecting. For a register
snapshot from CPU0, the CPU1 CSFR mirror is `0xF883FExx` and CPU2 is
`0xF885FExx` (CORE_ID, PCXI, FCX, ICR). `ULMK_OCD_CFG` changes the
`debug.sh` target file, but its exit helper `ulmk_release_run` exists
only in the CPU0 HIL configuration.

## Preserve a failed standalone boot

If ESR0 turns red after a button or power reset, **do not reset again
or reconnect with the default configuration**. From the same board
directory run scripts/hil-reset-cause.sh
with TAS available. It hot-attaches, reads CPU0 PC through the mirror at
`0xF881FE08` and collects reset and SMU status. A normal
`connect_assert_srst` can erase the evidence. Keep the dump with the ELF
before returning to the [boot checks](../scripts/README.md).

## Reference

- [`tc275_lite_hil.cfg`](tc275_lite_hil.cfg)
- [`scripts/hil-silicon-smp-smoke.sh`](../scripts/hil-silicon-smp-smoke.sh) — SMP smoke
- [`tc275_lite_hil_smp.cfg`](tc275_lite_hil_smp.cfg)
- [`tc275_lite.cfg`](tc275_lite.cfg)
- [`target/infineon/tc27x.cfg`](target/infineon/tc27x.cfg) — tc27x.cfg
- [`tc275_lite_hotattach.cfg`](tc275_lite_hotattach.cfg)
- [`scripts/hil-reset-cause.sh`](../scripts/hil-reset-cause.sh)
