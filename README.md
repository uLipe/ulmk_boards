# ulmk on real boards

[![Leia esta documentação em Português (Brasil)](docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

Start with a blinking light. Then send a frame and watch it come back.
This repository supplies the wiring definitions, drivers and examples that
let the same microkernel run on two kits.

## Choose a kit

| If you want to… | Open the board guide |
|---|---|
| Follow the frame experiment or run on three cores | [Infineon AURIX TC275 Lite Kit](tc275_lite/README.md) |
| Drive a parallel display and read touch on a single core | [Witte Technology Linum](witte_linum/README.md) |

## Send a CAN frame

Keep `ulmk`, `ulmk_boards` and `ulmk_userspace_drivers` side by side.
With Python 3, Docker and the [TC27D dependencies](tc275_lite/deps/README.md),
run this in **`ulmk/`** to build one application without flashing:

```bash
python3 tools/dev.py build --board ../ulmk_boards/tc275_lite \
    --clean --no-components --component board_can_loopback
```

That demo sends eight bytes in internal loopback. After the
[bench setup](docs/en/getting-started/index.md), compare `tx id=0x321`
and `rx id=0x321` on the kit UART. The **Linum** demo needs a physical
bus between two controllers and uses `0x123` instead.

For your own application, start with one byte. Here is the exchange
function from `my_can`, a separate component. Its root starts the device
manager, opens the two references and sets the receive filter to
`FRAME_ID` (`0x321`) before calling this function in userspace.

<!-- example: examples/my_can/root_thread.c#exchange -->
```c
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

Only `matched seq=` confirms the comparison. A lone `tx` can mean the
client is still blocked in receive. [Build `my_can` for both boards](docs/en/user-guide/index.md)
without hardware, then check one kit at a time.

## Read in order

1. [What the board supplies](docs/en/overview/index.md)
2. [Build, flash and observe the first boot](docs/en/getting-started/index.md)
3. [Write your own CAN application](docs/en/user-guide/index.md)
4. [Follow a driver call through an interrupt](docs/en/developer-guide/index.md)
5. [Bring up a new board](docs/en/porting/index.md)

Already at the bench? Keep the [command and source reference](docs/en/reference/index.md) open.
