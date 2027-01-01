# Write a CAN application for both kits

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/user-guide/index.md)

Build `my_can` without hardware first. It sends an 11-bit identifier and
one sequence byte, then checks the frame that arrives. This is **not** the
supplied `board_can_loopback` demo. At the bench you can also
[check the supplied demos](#check-the-supplied-demos).

## Create an empty component

Follow [build preparation](../getting-started/index.md) for **both** kits,
including the Docker image. Use Bash in **`ulmk/`** on the host throughout.
Create a new sibling directory, outside the three checkouts:

```bash
mkdir ../my_can
```

You write just `../my_can/CMakeLists.txt` and `../my_can/root_thread.c`.
The supplied build script selects the compiler and BSP. The BSP already
provides the memory map, device tree (DTS), drivers, timer and console.

## Select one root and a device profile

Save this complete `CMakeLists.txt`:

<!-- example: examples/my_can/CMakeLists.txt -->
```cmake
# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20)

ulmk_component_register(
	NAME my_can
	ENABLED OFF
	REQUIRES ulmk_userspace_drivers
	SOURCES root_thread.c
	ROOT_THREAD
)
if(NOT TARGET ulmk_comp_my_can)
	return()
endif()

get_filename_component(kit "${ULMK_CHIP_DIR}" NAME)
if("${kit}" STREQUAL "tc275_lite")
	set(profile can0)
elseif("${kit}" STREQUAL "witte_linum")
	set(profile can0 can1)
else()
	message(FATAL_ERROR "No CAN profile for ${kit}")
endif()

set_property(GLOBAL PROPERTY ULMK_DEVICES_my_can ${profile})
list(GET profile -1 receiver)
target_compile_definitions(ulmk_comp_my_can PRIVATE RX_PATH="/dev/${receiver}")
```

`ROOT_THREAD` supplies the image's only application entry point. The
script explicitly enables `my_can` and its `REQUIRES` dependency. The
suffix of `ULMK_DEVICES_my_can` must match `NAME`. Its values are node
names under `/ulmk-devices` in each kit's `dts/board.dts`, not paths.
Here the last node supplies the receive path. Both use `ulmk,can`.

| BSP directory | Selected nodes | Services started first | Frame route at 500 kbit/s |
|---|---|---|---|
| `tc275_lite` | `can0` | `console` → `base` | `/dev/can0` → same device, internal loopback |
| `witte_linum` | `can0 can1` | `base` (includes RTT console) | `/dev/can0` → physical bus → `/dev/can1` |

The script preserves those directory names in `ULMK_CHIP_DIR`. Use it
for this example: `dev.py` mounts an external board as `/board` and does
not discover `../my_can`. Do not edit the generated `board.dtb`,
`devices.inc` or linker script.

## Send and check one byte

Start `root_thread.c` with this block. A classic CAN frame carries 0–8
bytes and a standard ID up to `0x7ff`. Check the length before reading
the byte. A successful send confirms TX at the controller, not reception.

<!-- example: examples/my_can/root_thread.c#client -->
```c
/* SPDX-License-Identifier: MIT */
#include <stdbool.h>
#include <stdint.h>
#include <ulmk/can.h>
#include <ulmk/microkernel.h>
#include "board_console.h"
#include "board_timer.h"

#define FRAME_ID	0x321u

static bool exchange(const ulmk_dev_t *sender, const ulmk_dev_t *receiver,
		     uint8_t seq)
{
	ulmk_can_frame_t tx = { .id = FRAME_ID, .dlc = 1u, .data = { seq } };
	ulmk_can_frame_t rx;
	int rc;

	rc = ulmk_can_send(sender, &tx);
	if (rc != ULMK_OK) {
		board_console_printf("send rc=%d\r\n", rc);
		return false;
	}
	board_console_printf("tx seq=%u\r\n", (uint32_t)seq);
	rc = ulmk_can_recv(receiver, &rx);
	if (rc != ULMK_OK) {
		board_console_printf("recv rc=%d\r\n", rc);
		return false;
	}
	if (rx.id != tx.id || rx.dlc != tx.dlc || rx.data[0] != seq) {
		board_console_puts("CAN mismatch\r\n");
		return false;
	}
	board_console_printf("matched seq=%u\r\n", (uint32_t)rx.data[0]);
	return true;
}
```

## Start services and own the references

Append this block to **the same file**. The kernel enters `ulmk_root_thread`,
not `main`. Call the device manager (DM) once. On failure the console
may not exist and some servers may already be running: exit without
retrying. On success use `board_console_*` through IPC.

<!-- example: examples/my_can/root_thread.c#root -->
```c
static void close_device(ulmk_dev_t *dev)
{
	int rc;

	rc = ulmk_device_close(dev);
	if (rc != ULMK_OK) {
		board_console_printf("close rc=%d\r\n", rc);
	}
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_dev_t sender;
	ulmk_dev_t receiver;
	uint8_t seq = 0u;
	int rc;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	board_console_puts("my_can: /dev/can0 -> " RX_PATH "\r\n");
	rc = ulmk_device_open("/dev/can0", &sender);
	if (rc != ULMK_OK) {
		board_console_printf("open TX rc=%d\r\n", rc);
		ulmk_thread_exit();
	}
	rc = ulmk_device_open(RX_PATH, &receiver);
	if (rc != ULMK_OK) {
		board_console_printf("open RX rc=%d\r\n", rc);
		goto close_sender;
	}
	rc = ulmk_can_set_filter(&receiver, FRAME_ID, ULMK_CAN_ID_MASK);
	if (rc != ULMK_OK) {
		board_console_printf("filter rc=%d\r\n", rc);
		goto close_receiver;
	}
	while (exchange(&sender, &receiver, seq++)) {
		rc = board_timer_sleep_us_checked(200000u);
		if (rc != ULMK_OK) {
			board_console_printf("sleep rc=%d\r\n", rc);
			break;
		}
	}
close_receiver:
	close_device(&receiver);
close_sender:
	close_device(&sender);
	ulmk_thread_exit();
}
```

For PURE devices `open` looks up the static registry locally. CAN calls
go directly to the server over IPC. Each thread opens its own references
and closes only successful opens. On TC275 both references reach **one**
server: the filter is shared, and a blocked receive prevents another
client from sending or changing the filter there. Send first.
`ULMK_CAN_ID_MASK` requires all 11 ID bits to match.

## Build and change the profile without a kit

Run from `ulmk/`. This command mounts the parent directory read-only.
The script exposes your component as the only sibling app in a temporary
tree, runs CMake twice under `/tmp` and checks the generated registry
and the route string in each ELF. The build outputs disappear on exit.

```bash
build_my_can() {
    docker run --rm --pull=never --network none \
        -v "$(cd .. && pwd):/repos:ro" -w /repos/ulmk_boards \
        "$@" ulipe-microkernel:dev bash examples/build-my-can.sh /repos/my_can
}
build_my_can
```

Look for `ROOT_THREAD: my_can` twice and these two build results:

```text
tc275_lite: my_can linked (can0 -> can0)
witte_linum: my_can linked (can0 -> can1)
```

In your `CMakeLists.txt` change only `set(profile can0 can1)` to
`set(profile can0 can2)` and run `build_my_can` again. TC275 still
links; Linum configuration fails with `unknown service can2`. Restore
`can1` and rerun. Two successful links prove neither boot nor CAN traffic.

To compare against the **supplied** `examples/my_can` in CI, omit the
application argument. From `ulmk/` the results should be identical:

```bash
docker run --rm --pull=never --network none \
    -v "$(cd .. && pwd):/repos:ro" -w /repos/ulmk_boards \
    ulipe-microkernel:dev bash examples/build-my-can.sh
```

## Verify your application at the bench

To keep both ELFs, give the container an empty output directory:

```bash
images=$(mktemp -d)
build_my_can -v "$images:/out" -e OUT=/out
```

Stop on error. Set `BOARD` and `CAP` for **one** kit and prepare its
probe as in [first boot](../getting-started/index.md). Leave the TC275
bus disconnected. For Linum connect FDCAN1 and FDCAN2 via transceivers
on an isolated, terminated 500 kbit/s test bus. Do not connect to live
equipment. The next command **replaces firmware**:

```bash
"$CAP" "$images/${BOARD##*/}.elf" 'matched seq=[0-9]+' 5
```

These are expected hardware checks, not a capture of this example.
Check several `tx seq=` and `matched seq=` pairs for the same byte,
advancing modulo 256. The script only requires one match. The root
sleeps 200,000 µs after each comparison. To distinguish your build,
change the initial `seq` to `42u`, rebuild with `OUT` as above and
repeat capture. The first byte is now 42; a late UART attach may miss it.

| Symptom | What to check |
|---|---|
| No `my_can:` banner | Verify transport, reset and inspect the DM return before assuming CAN started. |
| `open RX rc=-6` | `ULMK_ESRCH`: check `RX_PATH` against the selected DTS paths. |
| `send rc=-7` | `ULMK_ETIMEOUT` does not cancel a pending TX. Check bus, bitrate and ACK before restarting. |
| `tx` only | Receive blocks without a deadline. Check the receiver, filter and bus; the sleep has not begun. |
| `CAN mismatch` | Compare ID, length and sequence; exclude another sender using the same ID. |

## Check the supplied demos

Use `build_demo`, `$CAP` and the original `$ELF` from first boot.
These are independent applications, not output from `my_can`. Run only
the commands for your kit. **Each capture programs the target again.**

### TC275: compare the bytes

The [kit demo](../../../tc275_lite/components/README.md)
uses internal loopback at 500 kbit/s. Every 200 ms it sends identifier
`0x321` and eight bytes. The first four encode a little-endian counter;
the last four stay `CA FE BA BE`.

```bash
build_demo board_can_loopback && "$CAP" "$ELF" 'rx id=0x321' 15
```

![TC275 console capture: successive CAN transmit and receive lines show the same frame identifier and payload](../../assets/animations/board-console.gif)

[Transcript](../../assets/animations/board-console.txt) · Recorded excerpt with edited pauses.

Compare each `tx` with its `rx`, then check that the next pair advances.
The expression only checks the received identifier. This experiment does
not validate a cable, termination or another node on an external bus.

### Linum: connect two controllers

Despite its name, this demo uses two controllers:
`/dev/can0` transmits and `/dev/can1` receives.
The DTS selects external operation. Connect FDCAN1
and FDCAN2 through a suitable, terminated 500 kbit/s test bus, isolated
from live equipment. Expect `tx id=123` followed by `rx id=123`.

```bash
build_demo board_can_loopback && "$CAP" "$ELF" 'rx id=123' 5
```

No bus available? Read the on-board flash identification instead. `TC OK`
indicates transfer completion, not a recognized manufacturer.

```bash
build_demo board_qspi_jedec && "$CAP" "$ELF" 'QSPI: PASS' 5
```

### Linum: display and touch

On **Linum only**, try these `ulmk_apps` roots in separate images. The
first opens `/dev/screen0`; the second needs only `/dev/input0` and its dependencies.

```bash
build_demo display_hello && "$CAP" "$ELF" 'display_hello: PASS' 10
build_demo display_touch && "$CAP" "$ELF" 'press' 15
```

Look for a blue frame first. In the second run touch the panel during the
capture. `display_touch: ready` is a startup marker; only `press`
shows an input event.

Next: [Implement a driver call](../developer-guide/index.md).
