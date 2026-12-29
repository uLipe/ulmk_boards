# Implement a userspace driver call

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/developer-guide/index.md)

Read the three identification bytes of the Linum's serial flash. The
application has a destination array, the controller has a FIFO, and only
the server needs to know where the controller lives. The call looks
synchronous to the application even though an interrupt completes the read.

![A client sends a request through an endpoint. The server starts the transfer, waits for an interrupt notification and replies to the application.](../../assets/diagrams/driver.en.png)

[Draw.io source](../../assets/diagrams/driver.en.drawio)

The diagram shows the usual order: clear the device event, then acknowledge
the interrupt line. The Linum flash controller has a separate FIFO drain
step, so pay attention to the two acknowledgements in `wait_tc` below.

## Start the server before making the call

The [JEDEC root](../../../witte_linum/components/board_qspi_jedec/src/root_thread.c)
starts board services, then calls `qspi_init(0u)` and checks the thread ID.
The [server implementation](../../../witte_linum/drivers/qspi/src/server.c)
creates an endpoint for requests and a notification for completion. These
are different objects: a client sends a request; the kernel signals the
notification when the hardware interrupts.

`ulmk_irq_bind_hw` ties board line **5** to notification bit **0**, using
the encoded NVIC source **92** from [board_config.h](../../../witte_linum/board_config.h).
`qspi_init` enables the line, creates a `ULMK_PRIV_DRIVER` thread and grants
`ULMK_CAP_MAP_PERIPH` and `ULMK_CAP_IRQ`. The returned ID belongs to that
thread. Start dependencies from the root, never by spawning another server
inside a running server.

## Define the message before touching registers

The [public API](../../../witte_linum/drivers/qspi/include/qspi.h) exposes
`qspi_cmd_read`. The demo uses `qspi_cmd_read_dbg` for extra diagnostics.
Both use the same [private label](../../../witte_linum/drivers/qspi/src/qspi_internal.h).
For this request the wire format is:

| Field | Request | Reply |
|---|---|---|
| `label` | `QSPI_MSG_CMD_READ` | `0` |
| `words[0]` | `0x9F` (read ID) | Signed operation status |
| `words[1]` | `3` bytes | Status register snapshot |
| `words[2]` | Unused | ID bytes, first byte in bits 7:0 |
| `words[5]` | Unused | Control register snapshot |

The [client](../../../witte_linum/drivers/qspi/src/client.c) rejects a null
destination or a length outside 1–16. It calls `ulmk_ep_call`, checks the
transport result first and only unpacks bytes if the operation also
succeeded. The pointer stays in the caller. Keep diagnostics separate
from payload in new messages: here `words[5]` overlaps bytes 13–16 of a
long reply. The three-byte example does not use that space.

## Complete the request on the server

1. `qspi_server` maps the controller with `ULMK_MMAP_PERIPH`, configures
   the pins and receives both the message and the sender's ID via `ulmk_ep_recv`.
   Recheck the label and length here, even if the client checked them.
2. For `0x9F`, `do_cmd_read` resets and wakes the flash, sets the length
   register to `3 - 1` and starts an indirect read.
3. `wait_tc` acknowledges the line around `ulmk_notif_wait` and verifies
   the transfer-complete flag. The notification is a wakeup, not the
   result. This controller leaves the flag set until the FIFO is drained.
4. The server packs the three bytes and calls `ulmk_ep_reply(sender, &reply)`.
   The root prints the bytes and checks the manufacturer. If only `TC OK`
   appears, check the flash and pins before changing the interrupt route.

## Test the IPC format without a board

Keep byte packing and length checks in the driver's private header. The
client calls the endpoint; the server decodes the request before starting
the controller. Do not assume that two drivers share a wire format:

| Driver | Request | Successful reply |
|---|---|---|
| [TC275 CAN](../../../tc275_lite/drivers/can/src/can_internal.h) | SEND: ID, DLC, then two data words | RECV: status, ID with DLC at bit 16, then two data words |
| [TC275 I2C](../../../tc275_lite/drivers/i2c/src/i2c_internal.h) | Address, length, up to 8 bytes | Byte count, then data from word 1 |
| [P4 SPI](../../../esp32p4_ev_function/drivers/spi/src/_spi.h) | Length, reserved word, 1–16 bytes | Status, then data from word 1 |
| [Linum I2C](../../../witte_linum/drivers/i2c/src/i2c_internal.h) | Address, lengths, data from word 2 | Status, reserved word, up to 16 bytes from word 2 |

On Linum, `i2c_writeread` sends one request (1–4 bytes out, 1–16 in).
The server waits for STOP before starting the read. A failed write ends
the request. The [DMA client](../../../witte_linum/drivers/dma/src/client.c)
splits a 16-byte write into two LOAD messages of 12 and 4 bytes, then
arms the stream. On TC275, `i2c_writeread` makes two separate IPC calls.

Run the [codec tests](../../../tests/ipc_codecs/Makefile) from the root of
`ulmk_boards`, with `ulmk` alongside it:

```bash
docker run --rm --network none --tmpfs /tmp:exec \
  -v "$PWD:/ulmk_boards:ro" -v "$PWD/../ulmk:/ulmk:ro" \
  -w /ulmk_boards/tests/ipc_codecs ulipe-microkernel:dev \
  make BUILD=/tmp/codecs clean gen_config all run
```

The tests use real IPC clients and a simulated endpoint. The Linum test
also runs the I2C dispatcher with registers in RAM. Verify IRQ delivery,
DMA cache coherency and electrical timing on the boards.

## Extend the pattern

For multiple controllers, index state, endpoints and threads by instance;
see the [P4 UART server](../../../esp32p4_ev_function/drivers/uart/src/server.c).
Validate every allocation, grant, mapping and bind. Define how a partial
start unwinds and how timeouts return an error to the waiting client.
Exercise a bad length, a failed initialization and two successive reads:
the second one catches a line that was never rearmed.

Prefer a notification to polling. A rare exception is a hardware deadline
shorter than a thread wakeup: [P4 display refresh](../../../esp32p4_ev_function/drivers/dsi/src/dsi_fb.c)
uses `ulmk_irq_attach_hw` to revalidate a descriptor and restart DMA. While
streaming, `true` requests kernel acknowledgement and notification. Keep
that privileged callback free of syscalls, logging, loops, ROM calls and
cache maintenance. Leave the frame operation to the userspace server.

Next: [Bring up a new board](../porting/index.md).
