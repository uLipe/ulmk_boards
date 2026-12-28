# TC275 Lite dual AMP: exchange messages between two ulmk kernels

[![Leia esta documentação em Português (Brasil)](../../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

[All boards](../../../README.md) · [First project](../../README.md) · [SMP tutorial](../../components/README.md#one-kernel-on-three-cores) · [Silicon checks](../../scripts/README.md)

Asymmetric multiprocessing (AMP) with `SMP=0 DUAL=1` selects two
single-core (UP) images. CPU0 boots the board, owns the
console and starts CPU2. CPU1 stays parked. CPU2 has its own kernel,
MPU, tick, root thread, IRQ driver and unprivileged echo service. It is
physical CPU2 but logical CPU0 in its own kernel. This is a cold-start
test, not an SMP secondary boot or a live attach.

![CPU0 and CPU2 exchange requests and replies through shared DSPR2 and STM2 interrupts. CPU2 calls a local echo service over IPC; CPU1 stays parked.](../../../docs/assets/diagrams/dual.en.png)

[Draw.io source](../../../docs/assets/diagrams/dual.en.drawio)

Only the message crosses kernels. CPU2 owns the service endpoint and
the bridge owns its IRQ notification. Neither handle is meaningful on CPU0.

## Build and inspect the images without hardware

The build starts in **`ulmk_assymetric/ports/tc275`**, not here. The port
reuses the bare-metal host, loader, virtqueues, direct echoes, RPC tickets
and local IPC baseline. This [Makefile](Makefile) builds the second SDK;
the board profile adds the dual-only handshake. Only the bare-metal
profiles exercise streaming.

Use sibling checkouts of `ulmk`, `ulmk_assymetric` and `ulmk_boards`,
the [TC27D iLLD dependency](../../deps/README.md) and the `ulipe-microkernel:dev`
image. The TriCore port must support `ULMK_TRICORE_BOOT_CPU` in startup,
IRQ exit, CPU ID and tick routing. Run from `ulmk_assymetric`:

```sh
set -eu
build_gate() {
  docker run --rm --user "$(id -u):$(id -g)" \
    -v "$PWD:/amp" -v "$(realpath ../ulmk):/workspace:ro" \
    -v "$(realpath ../ulmk_boards/tc275_lite):/board:ro" \
    -w /amp ulipe-microkernel:dev \
    make -s -C ports/tc275 "SMP=$1" "DUAL=$2" clean run
}
build_gate 0 1
```

`run` builds and checks the ELFs; it does not access the board. The
dual artifacts live in `ports/tc275/build-dual/`. **Only `host.elf` is
flashable**. It includes the original BMHD and the stripped CPU2
`payload.elf`. `cpu2.elf` retains symbols for inspection. The host
preflight checks the loader windows, BMHD, PFlash budget and embedded
bytes. [verify_dual.py](verify_dual.py) additionally checks the CPU2 compile flags,
startup guard, CSA segment calculation, logical IRQ slot, STM1 selection,
strong local watchdog/EndInit hooks, privilege placement and RAM bounds.
The build rejects `SMP=1 DUAL=1`: the SMP host would need STM1.

## Trace ownership during boot

### Memory and startup

Compare the [AMP topology](topology.dts) with the [CPU2 inventory](dts/board.dts).
The code has different addresses for the loader and the executing CPU:

| Region | CPU0 address | CPU2 address | Size |
|---|---|---|---:|
| CPU2 code, RX | `0x50100000` | `0xc0000000` | 32 KiB |
| CPU2 private DSPR, RW | `0x50008000` | `0x50008000` | 64 KiB |
| Shared DSPR2 | `0x50018000` | `0x50018000` | 16 KiB |
| Driver STM2 slice, TIM0 through ISCR | `0xf0000210` | `0xf0000210` | 56 B |

CPU0 checks that CPU2 is halted and the required lines are idle, removes
STM1 from its root's resource mask, initializes scratchpad ECC and loads
both CPU2 `PT_LOAD` segments before calling `ulmk_board_cpu_start`.
The remote linker places initialized data directly at its destination
(LMA = VMA). CSA links need global DSPR segment 5, not the local `0xd...`
alias. The CPU2 SDK has no `USER_HEAP` resource and never initializes
the host's DSPR1 heap. The low BSP secondary reservations are untouched.

The remote uses `-DULMK_TRICORE_BOOT_CPU=2 -DULMK_ARCH_NUM_CPU=1` for
kernel C and assembly. [local_init.c](local_init.c) wraps the board init call so only
the local watchdog is disabled. The link takes the BSP's CPU-local
watchdog and EndInit routines from `board_init.c.obj`; section GC removes
the primary PLL, Safety WDT, board probe and CPU launch paths. No second
BMHD, PFlash execution slot or second flash operation is needed.

### Ticks and message interrupts

| Function | Peripheral | SRC | Target / SRPN |
|---|---|---|---|
| Host tick | STM0 CMP0 | `0xf0038490` | CPU0 / 2 |
| Remote tick | STM1 CMP0 | `0xf0038498` | CPU2 / 2 |
| Request | STM2 CMP0 SR0 | `0xf00384a0` | CPU2 / 10 |
| Boot ready and replies | STM2 CMP1 SR1 | `0xf00384a4` | CPU0 / 10 |

On TC27D the STM1 **base is `0xf0000100`**, CMP0 is `0xf0000130`.
The tick rewrites the entire STM1 ICR, so a second compare on STM1
would not be independent. Instead, only one side owns STM2 at a time:
the receiver clears its compare and acknowledges its IRQ before a new
one-shot can be armed. Both directions use a 5,000-tick (50 µs) lead.
Neither driver needs an SRC mapping, IRQ attach or a polling loop.

### Handshake and echo

Follow [dual_host.c](dual_host.c) and [remote.c](remote.c) together.
The [shared definitions](_dual.h) specify the ready marker `0x554c4d32`
and the queue area of 8192 bytes.

1. CPU0 starts its tick and sleeps 1,500 ms to allow UART capture after
   reset. Its driver binds and enables SR1, maps the two resources, sets
   the host-armed word at `0x5001bffc` and waits up to 3 s on a notification.
2. CPU2 starts its own tick. Its root creates the echo endpoint, a
   `ULMK_CAP_NONE` service and the bridge driver. The bridge binds and
   enables SR0, completes two `ulmk_sleep_ms(1000)` calls and checks the
   host-armed word once. If CPU0 is late, CPU2 fails closed; no retry.
   CPU2 publishes progress at `0x5001bfc0` and signals SR1. The host
   requires the notification, ready marker, two wakes, 1.9–2.5 s elapsed
   on STM2 and zero initial calls before issuing HELLO.
3. After HELLO/OFFER/READY, CPU0 runs its local IPC baseline and sends
   128 direct and 128 RPC six-word requests to service 0. For every
   request CPU2 calls the local service with a 500 ms IPC timeout.
   The service receives and replies with the payload and a monotonically
   increasing call count in the IPC label. The bridge checks the count
   before returning the response. CPU0 checks every echo, all 256 local
   calls, IRQ shutdown and the final CPU0 IPC rendezvous.

If `DUAL: wait=` appears, inspect `stage`, `sleeps`, `calls` and `ICR`
before looking at the payload. Two wakes alone do not prove that SR1
reached CPU0. A call-count mismatch after READY points to the exchange
or local IPC phase.

## Run the three profiles on silicon

Keep the same `ulmk_assymetric` shell and `build_gate` function. Use
exclusive access to the TC275 Lite and a [TAS session](../../scripts/README-openocd.md)
restricted to that kit. On the reference bench `udevadm info -q property -n /dev/ttyUSB1`
identified `058b:0043`, serial `LK7WL3NX`, interface 01. Substitute your
verified VCOM. Stop if the device is unexpected or busy. Close OpenOCD
and serial clients; standalone helpers can terminate them. The BSP script
replaces application PFlash and opens ASCLIN0 at 115200 **after** flash
and release. Do not program either CPU2 ELF separately.

Run the [complete UP and SMP silicon regression](../../scripts/README.md)
before the AMP captures. This also requires the sibling `ulmk_apps`
checkout and pySerial. Stop on failure. Rebuild each profile cleanly
and capture the three images in order, with a 12 s UART window each.

```sh
export ULMK_HIL_SERIAL=/dev/ttyUSB1
../ulmk_boards/tc275_lite/scripts/hil-silicon-regression.sh

capture() {
  bash ../ulmk_boards/tc275_lite/scripts/hil-serial-capture.sh \
    "$PWD/ports/tc275/$1/host.elf" "AMP_TC275: PASS host=$2 remote=CPU2" 12
}

build_gate 0 0
build_gate 1 0
build_gate 0 1
capture build UP
capture build-smp SMP2
capture build-dual DUAL-UP
```

## Interpret the recorded HIL run of 2026-12-28

The recorded setup used 272 CSAs on CPU0 and 128 on CPU2. The silicon suite
passed 15/15 UP and 17/17 SMP before the three AMP captures. The following
is the dual UART output:

```text
DUAL: CPU2 stage=554c4d32 sleeps=2 elapsed=204904525 hz=100000000
AMP: HELLO OFFER READY service=0
AMP DUAL-UP ipc_cpu0_cpu0: RTT ticks n=128 hz=100000000 p50=4118 p95=4118 p99=4628 max=4667 pp=887
AMP DUAL-UP direct: RTT ticks n=128 hz=100000000 p50=21294 p95=21805 p99=21854 max=22276 pp=985
AMP DUAL-UP rpc: RTT ticks n=128 hz=100000000 p50=21742 p95=22252 p99=22306 max=22665 pp=926
DUAL: CPU2 service=0 local IPC calls=256 expected=256
AMP: CPU0 <-> CPU0 IPC before+after OK
AMP_TC275: PASS host=DUAL-UP remote=CPU2
```

The host's timed sleep returned and the remote completed both sleeps in
2.04904525 s on the 100 MHz STM2 timebase. This demonstrates progress of
both kernels' timer paths, not exact 1 kHz accuracy. CPU2 used 30,464 B of
PSPR2, 128 CSAs at `[0x5000bcc0, 0x5000dcc0)` and had 35,584 B of kernel
allocation pool before thread creation. The embedded ELF was 31,692 B.
The clean dual PFlash image packed by the BSP had SHA-256
`59bf73fc15604f8c1b1527944952182c93498e3b2940c1b0059f6c8479db2887`.

| Clean build | PFlash / sectors | Direct p50 / p99 µs | RPC p50 / p99 µs | Result |
|---|---|---:|---:|---|
| UP, bare-metal CPU2 | 65,184 B / 0–3 | 80.17 / 85.35 | 84.62 / 89.81 | PASS |
| SMP2, bare-metal CPU2 | 69,032 B / 0–4 | 99.55 / 107.22 | 105.22 / 112.94 | PASS |
| DUAL-UP, ulmk CPU2 | 87,816 B / 0–5 | 212.94 / 218.54 | 217.42 / 223.06 | PASS |

Both bare-metal runs also verified 256 stereo blocks with all four
credits returned and zero gaps, drops, overruns, misses or late returns.
The dual profile does not stream. Its RTT includes **two** 50 µs
compares, remote kernel scheduling and local IPC. The bare-metal path
uses one 5 µs compare and a GPSR reply; subtracting the rows does not
isolate kernel overhead. These short, serialized runs do not establish
WCET, fault containment against a hostile bus master or restart support.
