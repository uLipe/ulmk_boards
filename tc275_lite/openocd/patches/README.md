# Maintaining the TC275 Lite patches for aurix-openocd

[![Leia esta documentação em Português (Brasil)](../../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

[All boards](../../../README.md) · [TC275 Lite](../../README.md) · [Host tutorial](../../scripts/README-openocd.md) · [Target selection](../README.md)

## Understand the upstream baseline

The installer follows the
`aurix_support` branch of [go2sh/aurix-openocd](https://github.com/go2sh/aurix-openocd).
The `series` was tested against **`4fbdce8`**. A new checkout
of the branch may not match that revision.

| Apply in order | What must survive an update |
|---|---|
| `0001` | TC2xx PFlash page and burst `0x7A`, WR64 assembly loads, separate page entry and load, `HF_BUSY` check after each chunk. |
| `0002` | TC2xx GDB registers, hardware breakpoints and instruction stepping via `aurix_step`. |
| `0003` | Single TAS target fallback, PL0 WR64, one `send()` per PL0, split the queue at `pl0_max_rw`. |

## Rebuild and export changes

From `ulmk_boards/tc275_lite`, with the installer's source and configured
build directories, inspect local work before changing the clone:

```bash
source ~/.local/aurix/env.sh
SRC="$ULMK_AURIX_PREFIX/src/aurix-openocd"
BLD="$ULMK_AURIX_PREFIX/build/aurix-openocd"
git -C "$SRC" rev-parse --short HEAD
git -C "$SRC" status --short
```

For a clean compatible source tree, run `openocd/patches/apply.sh "$SRC"`.
`apply.sh` uses `patch -p1` in series order. **A failed dry
run also prints `skip (already applied)`**. Inspect `git -C "$SRC" diff HEAD`
for all three changes before rebuilding. Do not layer new patches blindly
over a previous set.

```bash
make -C "$BLD" -j"$(nproc)" && make -C "$BLD" install
```

To publish edited changes back into this BSP, keep the complete patch set
as local differences against the intended upstream `HEAD`. Run
`scripts/regen-openocd-patches.sh "$SRC"` only then. The exporter
overwrites all three diffs and the `aurix.c`, `aurix.h` and `tc3xx.c`
snapshots under `overlays/`. Review every output: changes already committed
in the clone are not in `git diff HEAD`. The installer uses the diffs,
not the snapshots.

## Check performance and standalone reset separately

| Programming path, about 55 KiB | Time | Button / PORST |
|---|---:|---|
| Page only (`0xAA`) | ~32–40 s | Worked |
| Burst `0x7A`, split entry, polling and TAS coalescing | **Target** ~18–25 s | Must still work |
| Fused entry/load, skipped poll or omitted final reset | ~15 s | Broken |

A 256-byte burst uses 37 operations. Splitting a fused sequence at 32
operations corrupted BMHD0 on the kit. Keep the split and the busy check.
`flash.sh` ends with a real `reset run` to clear
sticky halt/debug state (HARR/OEN); hot release alone is not equivalent.
Without OCDS the watchdog runs before CSA setup, so keep
`board_wdt_early.S`.

On a dedicated kit run the [boot and step checks](../../scripts/README.md),
then flash normally, disconnect OpenOCD and verify both button reset and
power-on boot. Preserve any [reset evidence](../README.md#preserve-a-failed-standalone-boot)
before reconnecting.

## Reference

- [`scripts/install-host-tools.sh`](../../scripts/install-host-tools.sh) — installer
- [`series`](series)
- [`0001-flash-nor-tc27x-tc2xx-support.patch`](0001-flash-nor-tc27x-tc2xx-support.patch) — 0001
- [`0002-target-aurix-tc2xx-debug-step.patch`](0002-target-aurix-tc2xx-debug-step.patch) — 0002
- [`0003-jtag-tas-client-sole-target.patch`](0003-jtag-tas-client-sole-target.patch) — 0003
- [`apply.sh`](apply.sh)
- [`scripts/regen-openocd-patches.sh`](../../scripts/regen-openocd-patches.sh) — exporter
- [`scripts/flash.sh`](../../scripts/flash.sh) — flash.sh
- [`board_wdt_early.S`](../../board_wdt_early.S)
