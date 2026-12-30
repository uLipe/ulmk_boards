# Implement a userspace driver call

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/developer-guide/index.md)

Read the three identification bytes of the Linum's serial flash. The
application has a destination array, the controller has a FIFO, and only
the server needs to know where the controller lives. The call looks
synchronous to the application even though an interrupt completes the read.

![A client sends a request through an endpoint. The server starts the transfer, waits for an interrupt notification and replies to the application.](../../assets/diagrams/driver.en.png)

[Draw.io source](../../assets/diagrams/driver.en.drawio)

## Start the server before making the call

The [JEDEC root](../../../witte_linum/components/board_qspi_jedec/src/root_thread.c)
calls `ulmk_device_manager_init(info)` for the `qspi0` profile and checks
`ulmk_device_open("/dev/qspi0", &flash)`. Unlike a PURE device, this
[custom device](../../../witte_linum/dts/board.dts) handles generic `OPEN`. The
[server](../../../witte_linum/drivers/qspi/src/server.c) gets only the QSPI
resource, `ULMK_CAP_MAP_PERIPH` and `ULMK_CAP_IRQ`. The root blocks on a
startup message. The server maps the controller, requests pads through
pinmux and binds board IRQ **5** (NVIC source **92**) to bit **0** of a
notification. See [board_config.h](../../../witte_linum/board_config.h).
Only after a successful reply is the endpoint published for client calls.
Do not repeat the manager bootstrap after a partial failure.

## Define the message before touching registers

The demo calls `ulmk_ioctl` with [QSPI_IOCTL_JEDEC](../../../witte_linum/drivers/qspi/include/qspi.h).
The controller server runs `ulmk_dev_serve` itself. Its callback sends
`0x9F` and reads three bytes. The reply uses four words:

| Word | Meaning |
|---|---|
| 0 | Signed operation status |
| 1 | Three ID bytes, first byte in bits 7:0, valid on success |
| 2, 3 | Status (`SR`) and control (`CR`) snapshots |

The independent native client uses a different [private label](../../../witte_linum/drivers/qspi/src/qspi_internal.h).
For a native command read the wire format is:

| Field | Request | Reply |
|---|---|---|
| `label` | `QSPI_MSG_CMD_READ` | Control register snapshot (`CR`) |
| `words[0]` | `0x9F` (read ID) | Signed operation status |
| `words[1]` | `3` bytes | Status register snapshot |
| `words[2]` | Unused | ID bytes, first byte in bits 7:0 |
| `words[3..5]` | Unused | Remaining data for longer replies, up to 16 bytes in total |

The [client](../../../witte_linum/drivers/qspi/src/client.c) rejects a null
destination or a length outside 1–16. It checks `ulmk_ep_call` first and
copies data only on operation success. The destination pointer stays local.
Using the reply label for `CR` keeps bytes 13–16 available for data.

## Complete the request on the server

1. The server validates the request again. The [backend](../../../witte_linum/drivers/qspi/src/hardware.c)
   uses CMSIS Device fields: CubeH7 lacks dedicated QUADSPI LL support and
   even `HAL_QSPI_Command_IT` polls BUSY using `HAL_GetTick`.
2. For `0x9F`, the backend resets and wakes the flash before the read. It
   clears old events, programs the length minus one and starts the transfer.
3. Each transfer waits up to 100 ms for an IRQ notification. Check completion,
   errors and FIFO byte count, drain the FIFO, clear the cause, issue a barrier
   and acknowledge the IRQ. If recovery needs an abort, its wait is 10 ms.
   Neither interval bounds the entire multi-command request.
4. The server returns status and diagnostics, plus bytes on success. The root
   checks the manufacturer. `TC OK` alone does not confirm a recognized ID.

## Test the IPC format without a board

Keep byte packing and length checks in the driver's private header. The
client calls the endpoint; the server decodes the request before starting
the controller. Do not assume that two drivers share a wire format:

| Driver | Request | Successful reply |
|---|---|---|
| [TC275 CAN](../../../tc275_lite/drivers/can/src/can_internal.h) | SEND: ID, DLC, then two data words | RECV: status, ID with DLC at bit 16, then two data words |
| [TC275 I2C](../../../tc275_lite/drivers/i2c/src/i2c_internal.h) | Address, length, up to 8 bytes | Byte count, then data from word 1 |
| [Linum I2C](../../../witte_linum/drivers/i2c/src/i2c_internal.h) | Address, lengths, data from word 2 | Status, reserved word, up to 16 bytes from word 2 |

On Linum, `i2c_writeread` sends one request (1–4 bytes out, 1–16 in).
The server waits for STOP before starting the read. A failed write ends
the request. The [DMA client](../../../witte_linum/drivers/dma/src/client.c)
splits a 16-byte write into two LOAD messages of 12 and 4 bytes, then
arms the stream. On TC275, `i2c_writeread` makes two separate IPC calls.

Run the [codec tests](../../../tests/ipc_codecs/Makefile) from the root of
`ulmk_boards`, with `ulmk` and `ulmk_userspace_drivers` alongside it:

```bash
docker run --rm --network none --tmpfs /tmp:exec \
  -v "$PWD:/ulmk_boards:ro" -v "$PWD/../ulmk:/ulmk:ro" \
  -v "$PWD/../ulmk_userspace_drivers:/ulmk_userspace_drivers:ro" \
  -w /ulmk_boards/tests/ipc_codecs ulipe-microkernel:dev \
  make ULMK=/ulmk BUILD=/tmp/codecs clean gen_config all run
```

The codec tests use real clients and simulated endpoints. Linum also runs
I2C dispatch with a mock hardware phase. With both vendors' dependencies
installed, use the same command with `ipc_codecs` replaced by each suite
below:

- [Board startup](../../../tests/board_start/Makefile): clocks, resource probes,
  timer maps and sleep rounding. [HIL sessions](../../../tests/hil_sessions/Makefile)
  use temporary fixtures, not a physical probe.
- [TC275 transfers](../../../tests/tc275_transfers/Makefile): CAN, GPIO,
  scanner errors and the throttle demo's ADC failure policy.
- [Linum transfers](../../../tests/linum_transfers/Makefile): DMA, QSPI
  lengths 12/13/16, short FIFO, timeout, abort and recovery.
- [Portable drivers](../../../tests/portable/Makefile): build the servers
  in `../ulmk_userspace_drivers/classes/pwm/` and `classes/i2c/`
  with each board's controller backends. Both wait for a startup
  reply before publishing the endpoint. This does not imply identical wire
  formats or hardware limits. Verify IRQs, cache and timing on the boards.

## Design for partial startup and late interrupts

The root starts one server per controller and delegates only the resources it
needs. A valid TID identifies a thread; it does not prove the device works.
Distinguish preparation, thread creation and readiness. Let the root block
when the server needs to run. On failure, tell the caller, release acquired
resources where possible and invalidate stale IDs before retrying. Test a
failed map, bind or grant as well as a missing dependency.

Bind IRQs to notifications. Arm before starting the transfer, preserve early
completion, check the result, clear the cause and acknowledge in the order
required by the controller. Keep a single deadline with explicit units. A
timeout does not cancel DMA: quiesce the channel and discard stale events
before reusing it. Test two consecutive requests with a late IRQ between them.

For a latency-critical exception, see the [TC275 timer demo](../../../tc275_lite/components/board_irq_attach_blinky/src/root_thread.c).
Its privileged callback rearms the timer and returns `true` for kernel
acknowledgement and notification. No syscalls, vendor calls, loops, logging
or cache maintenance belong there. The userspace thread handles the LEDs.

## Specify DMA ownership

Document direction, alignment, size and lifetime for each buffer. Finish CPU
writes and any required cache clean and barrier before handing it to DMA.
Wait for completion and perform the required invalidation before consuming
received bytes. DMA completion alone does not mean the bus is idle. Check
peripheral status separately, including failures, before replying. Verify
that an early result survives until consumed and a timeout cannot corrupt
the next request. Only a kit can confirm the actual cache and IRQ behavior.

Next: [Bring up a new board](../porting/index.md).
