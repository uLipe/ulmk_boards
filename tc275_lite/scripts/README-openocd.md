# TC275 Lite host tools: TAS, flashing and GDB

[![Leia esta documentação em Português (Brasil)](../../docs/assets/icons/pt-BR.svg)](README-openocd.pt-BR.md)

[All boards](../../README.md) · [First project](../README.md) · [First boot tutorial](../../docs/en/getting-started/index.md) · [HIL](README.md)

Use Linux x86-64 on the USB host. The dev container builds the firmware;
the host runs Infineon's Tool Access Socket (TAS) server and a patched
OpenOCD client. The distribution's OpenOCD does not provide this setup.

## Install once

1. Download [Infineon TAS](https://www.infineon.com/design-resources/platforms/aurix-software-tools/aurix-tools/tas)
   in a browser ([8.3.0 package](https://softwaretools-hosting.infineon.com/packages/com.ifx.tb.tool.infineontoolaccesssockettas/versions/8.3.0/artifacts/DAS_8.3.0_linux_x64.deb/download)).
   `DAS_*` is a Linux package name here, not the Windows GUI. The installer
   tries `DAS_*` and `TAS_*` automatically if no archive is given; the API
   may require sign-in.
2. Review `install-host-tools.sh`. On Debian/Ubuntu
   it uses `sudo` for apt and USB rules, adds `plugdev` membership and
   grants mode `0666` to USB devices with vendor IDs `058b` and `0403`.
   On shared hosts, use `--skip-udev` and arrange narrower access.
3. From `ulmk_boards/tc275_lite/scripts` run:

```bash
./install-host-tools.sh --skip-ftdi \
  --tas-archive ~/Downloads/DAS_8.3.0_linux_x64.deb
```

The `.deb` bundles `libftd2xx` 1.4.27, compatible with Ubuntu 22.04.
`--skip-ftdi` skips the separate download. For older archives lacking
the library, omit that flag and pass `--ftdi-archive` with a local
[D2XX](https://ftdichip.com/drivers/d2xx-drivers/) `.tgz`. Releases
1.4.34/1.4.35 can require glibc 2.38+. The bundled copy takes precedence.

Check the final summary under `~/.local/aurix`: `lib/libftd2xx.so`,
`tas/` with `tas_server`, `bin/openocd`, `bin/tricore-elf-gcc` and
`bin/tricore-elf-gdb` (13.4.1 toolchain bundle), and `env.sh`. Use
`--prefix /opt/aurix` for a different writable destination. Source its
`env.sh` in each terminal to set `ULMK_AURIX_PREFIX`, `PATH`,
`LD_LIBRARY_PATH` and `ULMK_TAS_SERVER`. `aurix-env.sh`
also checks the original user's home via `SUDO_USER`.

## Start a dedicated session

After a group change, sign in again or run `newgrp plugdev`. Reconnect
the kit over USB and start TAS without sudo from the same directory:

```bash
source ~/.local/aurix/env.sh
./start-tas.sh
```

Leave this terminal open. `start-tas.sh` waits up to 15 s for
TCP 24817 and stops only its own child. An existing listener prevents a
second launch; confirm it serves this kit. Flash, debug and HIL share a
nonblocking `flock` on this checkout's board directory. They reject a
running OpenOCD rather than stopping it. Other checkouts do not share the
lock. Close other clients first.

**External TAS:** With DAS 8.3.0 an unrelated FT232 (`0403:6001`) can
hide the kit (`058b:0043`) from TAS. Instead of `start-tas.sh`, pass only
the kit's USB node to Docker **and** mask the FT232's sysfs entry. With
exactly one of each, rediscover both nodes after every reconnect:

```bash
(
  set -euo pipefail
  usb_node() {
    lsusb -d "$1" | awk 'NR==1 {sub(/:$/, "", $4); p="/dev/bus/usb/" $2 "/" $4}
                         END {if (NR != 1) exit 1; print p}'
  }
  kit=$(usb_node 058b:0043)
  ft=$(usb_node 0403:6001)
  mask=$(udevadm info -q path -n "$ft")
  docker run --rm -d --name ulmk-tc275-tas-isolated --user "$(id -u):$(id -g)" \
    --device="$kit:$kit:rw" --mount "type=tmpfs,dst=/sys$mask" \
    -v "$HOME/.local/aurix/tas/opt/Tools/DAS/8.3.0:/das:ro" \
    -v "$HOME/.local/aurix/lib:/aurix/lib:ro" -e LD_LIBRARY_PATH=/aurix/lib \
    -p 127.0.0.1:24817:24817 ubuntu:24.04 /das/bin/tas_server
)
```

Keep the UART on the host (`ULMK_HIL_SERIAL`, preferably the kit's
`/dev/serial/by-id/` interface 01). No host TAS PID is needed. If Docker
uses NAT without a listener in `/proc/net/tcp*`, confirm the service first
and set `ULMK_HIL_REQUIRE_TAS=0` to skip only the port check. When done,
the owner stops the container with `docker stop --timeout 5 ulmk-tc275-tas-isolated`.

Return to the [first project](../README.md) to build and flash. For an
already built image, in a second terminal in `tc275_lite/scripts`:

```bash
ELF="$(realpath ../../../build/ulipe-tricore-tc275_lite/ulmk)"
./flash.sh "$ELF"
```

This overwrites application PFlash. `flash.sh` uses
`elf-flash-hex.py` to pack only flash `PT_LOAD`
segments into linear Intel HEX at `0x80000000`. A raw ELF can misdirect
erase via RAM addresses. Erase and program require **separate OpenOCD
sessions**; a third session issues `reset run` to restore standalone boot.
Expect `flash + start — done` before opening the VCOM (115200 8N1).

`ULMK_FLASH_VERBOSE=1` shows paths and timings. The program budget
`ULMK_FLASH_TIMEOUT` defaults to 90 s; erase and release each allow 20 s.
`ULMK_FLASH_VERIFY=1` requests readback, which can fail on TAS. The default
`0` means that successful programming is not a byte-for-byte verification.

## Debug the matching image

After flashing, start `debug.sh` in terminal two. In a third
terminal, also in `tc275_lite/scripts`, run:

```bash
source ~/.local/aurix/env.sh
tricore-elf-gdb -ex 'target remote :3333' \
  ../../../build/ulipe-tricore-tc275_lite/ulmk
```

The default target is CPU0. See [target selection](../openocd/README.md)
for multiple cores or preserving a reset cause. Detach GDB and stop
`debug.sh` before flashing again. Its exit hook attempts a hot release;
this is not the standalone `reset run` check.

## Repair an installation

From `tc275_lite/scripts`, retry the OpenOCD stage after BSP updates:

```bash
./install-host-tools.sh --skip-apt --skip-ftdi --skip-tas \
  --skip-toolchain --skip-udev
```

The installer may reuse a build if patch markers already exist. For changed
patches see [manual rebuild and checks](../openocd/patches/README.md).
For a TAS-only retry, supply `--tas-archive` with `--skip-openocd`,
`--skip-toolchain`, `--skip-ftdi`, `--skip-apt` and `--skip-udev`.
`--quiet` hides commands; `--jobs N` limits the parallel build.

| Symptom | Next check |
|---|---|
| `openocd not found` or missing interface config | Source the correct `env.sh`. Expect `share/openocd/scripts/interface/tas_client.cfg` in the patched prefix. |
| `No matching target for OCDS` | Check the single kit, TAS listener and patch `0003`. |
| `Failed to start session` | Close stale OpenOCD or `tas_basic_client_rw` clients before retrying. |
| `Failed to execute flash erase sequence` or `run after write 0xaf005554 failed` | Check patch `0001` and the separate erase/write sessions. |
| `Failed to enque read` during verify | Known TAS readback issue. Distinguish this from a failed write. |
| `reg_num=36`, `Cannot insert breakpoint`, or stalled `s` / `stepi` | Check patch `0002`, hardware breakpoints and `hil-step-test.sh`. |
| Host GDB needs `GLIBC_2.38` | Use the container GDB with host networking or a compatible host. |
| USB denied or TAS exits | Check cable, FTDI library, udev rules and active groups. UART access is separate. |
| Configure fails | Check `autoconf automake libtool texinfo libusb-1.0-0-dev libhidapi-dev` and the installer apt stage. |

## Reference

- [`install-host-tools.sh`](install-host-tools.sh)
- [`aurix-env.sh`](aurix-env.sh)
- [`start-tas.sh`](start-tas.sh)
- [`flash.sh`](flash.sh)
- [`elf-flash-hex.py`](elf-flash-hex.py)
- [`debug.sh`](debug.sh)
- [`hil-step-test.sh`](hil-step-test.sh)
