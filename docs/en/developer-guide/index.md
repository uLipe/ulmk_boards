# Implement a userspace driver call

[![Leia esta documentação em Português (Brasil)](../../assets/icons/pt-BR.svg)](../../pt-BR/developer-guide/index.md)

Add `/dev/adc0` to a working BSP, then compare it with a JEDEC read from
`/dev/qspi0`. For ADC the portable class already implements the client,
codec and request loop (**PURE**). You supply controller operations and
startup. The flash has its own commands (**CUSTOM**) and uses the generic
device loop. In both cases the application makes a synchronous call; the
driver server, not its caller, touches the peripheral and waits for completion.

![A client sends a request through an endpoint. The server starts the transfer, waits for an interrupt notification and replies to the application.](../../assets/diagrams/driver.en.png)

[Draw.io source](../../assets/diagrams/driver.en.drawio)

## Connect ADC1 to the ADC class

Start with the dependencies from [first boot](../getting-started/index.md).
Paths below start at `ulmk_boards/witte_linum/`. The excerpts are already
present in this buildable board. Use them in the corresponding files of
a [new variant](../porting/index.md); do not append duplicate definitions.

### Separate physical resources from the service

From the STM32H753 reference manual (RM0433), device header and board
schematic identify the register range, clock gates, ADC input, DMA request
and both interrupt sources. In `dts/board.dts` enable the existing `adc1`
node from `zephyr.dts` (`reg` base `0x40022000`, size `0x400`). The window
must include the common ADC registers used during preparation.

<!-- example: witte_linum/dts/board.dts#adc-resource -->
```dts
&adc1 {
	status = "okay";
	ulmk,name = "ADC1";
	ulmk,id = <6>;
	ulmk,kind = "mmio";
};
```

Inside `/ulmk-devices` add a *logical* service. `adc0` is the selection
name, `ulmk,adc` selects `ulmk_start_adc`, and `/dev/adc0` is the public
path. Instance defaults to zero. `base` starts console, tick, pinmux, GPIO
and LEDs first. List every resource required for this service to work:

<!-- example: witte_linum/dts/board.dts#adc-device -->
```dts
		adc0 {
			compatible = "ulmk,adc";
			ulmk,class = "ADC";
			ulmk,path = "/dev/adc0";
			ulmk,depends-on = "base";
			ulmk,resources = "ADC1", "DMA1", "DMAMUX1";
		};
```

The resource list does not grant the ADC thread access to DMA registers.
The separate DMA server maps `DMA1` and `DMAMUX1`. In `board_config.h`
derive base and size from `ULMK_DT_ADC1_BASE` and `ULMK_DT_ADC1_SIZE`.
Assign `ULMK_BOARD_IRQ_ADC` slot 14 to `ULMK_BOARD_NVIC_ADC` source 18;
reserve DMA slot 0 for DMAMUX request 9, with a separate completion IRQ.

### Select sources and a root

In `board.cmake`, insert these lines inside `set(ULMK_BOARD_SOURCES ...)`.
The existing `client.c` is for the legacy API; a new PURE port needs no
second client. Keep `drivers/adc/include` in `ULMK_BOARD_INCLUDES` for that
API and vendor headers private to hardware code.

<!-- example: witte_linum/board.cmake#adc-sources -->
```cmake
	drivers/adc/src/hardware.c
	drivers/adc/src/server.c
	drivers/adc/src/client.c
```

At the end of the same file select DMA as an internal service. The included
`common/drivers.cmake` already supplies `adc=ADC`, pinmux and the class
include paths. Only extra bindings go here; `qspi=CUSTOM` is used below.

<!-- example: witte_linum/board.cmake#bindings -->
```cmake
set(ULMK_EXTRA_DRIVER_BINDINGS screen=SCREEN touch=INPUT qspi=CUSTOM)
set(ULMK_INTERNAL_SERVICES dma)
include("${CMAKE_CURRENT_LIST_DIR}/../common/drivers.cmake")
```

Select the service in the application's `components/board_adc_scan/CMakeLists.txt`
(complete file). A source in the BSP list alone does not start a device.

<!-- example: witte_linum/components/board_adc_scan/CMakeLists.txt -->
```cmake
ulmk_component_register(
	NAME board_adc_scan
	ENABLED OFF
	REQUIRES ulmk_userspace_drivers
	SOURCES src/root_thread.c
	ROOT_THREAD
)
set_property(GLOBAL PROPERTY ULMK_DEVICES_board_adc_scan adc0)
```

### Implement the hardware contract

Enable GPIO clocks for the pads and add these gates in `periph_clocks()`
in `board_init.c`. Leave RCC in the BSP. Before reusing this configuration
check the ADC clock limit for your silicon revision and resolution.

<!-- example: witte_linum/board_init.c#adc-clocks -->
```c
	LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_DMA1);
	LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_ADC12);
	/* Sync ADC to AHB (HCLK/2) — avoids needing a separate ker_ck source. */
	LL_RCC_SetADCClockSource(LL_RCC_ADC_CLKSOURCE_CLKP);
```

In `drivers/adc/src/_hardware.h` complete the opaque type declared by
`ulmk_userspace_drivers/classes/adc/_hardware.h`. This is the entire local
header; `adc_prepare` is a board operation, not a new public API.

<!-- example: witte_linum/drivers/adc/src/_hardware.h -->
```c
/* SPDX-License-Identifier: MIT */
#ifndef UL_LINUM_ADC_HARDWARE_H
#define UL_LINUM_ADC_HARDWARE_H

#include <adc.h>
#include <adc/_hardware.h>

struct adc_hw {
	void *regs;
};

int adc_prepare(struct adc_hw *hw, ulmk_notif_t ready);

#endif
```

In `drivers/adc/src/hardware.c` include `stdint.h`, `dma.h`, `pinmux.h`,
`board_ll.h` and the local `_hardware.h`. Define `ADC_READY_MS` as `10u`
and `ADC_DMA_WAIT_MS` as `100u`. Implement the following operations there.
The class validates the logical channel before calling `adc_hw_configure`.
Use the connector order in `board_config.h`: index 0 is PA3, **ADC input 15**,
not input 0. Ask pinmux for analog mode over IPC.

<!-- example: witte_linum/drivers/adc/src/hardware.c#pads -->
```c
struct adc_pad {
	uint8_t port;
	uint8_t pin;
	uint8_t channel;
};

static const struct adc_pad g_pads[ADC_CH_MAX] = {
	{ 0u, 3u, ULMK_BOARD_ADC_CH0 }, { 0u, 4u, ULMK_BOARD_ADC_CH1 },
	{ 0u, 6u, ULMK_BOARD_ADC_CH2 }, { 1u, 0u, ULMK_BOARD_ADC_CH3 },
	{ 1u, 1u, ULMK_BOARD_ADC_CH4 }, { 8u, 0u, ULMK_BOARD_ADC_CH5 },
	{ 8u, 5u, ULMK_BOARD_ADC_CH6 }, { 7u, 2u, ULMK_BOARD_ADC_CH7 },
	{ 7u, 3u, ULMK_BOARD_ADC_CH8 }, { 8u, 6u, ULMK_BOARD_ADC_CH9 },
};

int adc_hw_configure(struct adc_hw *hw, uint8_t n)
{
	pinmux_cfg_t pad = { .dir = PINMUX_DIR_ANALOG };

	(void)hw;
	pad.port = g_pads[n].port;
	pad.pin = g_pads[n].pin;
	return pinmux_config(0u, &pad);
}
```

During startup map ADC1 **in the server** and arm `ADRDY` before enabling
the converter. The common clock selection is synchronous divide-by-two.
The tick must already run for the regulator sleep and notification timeout.
The IRQ reports readiness, not a sample. Check the cause and acknowledge
even when the wait fails; preserve the first error.

<!-- example: witte_linum/drivers/adc/src/hardware.c#prepare -->
```c
int adc_prepare(struct adc_hw *hw, ulmk_notif_t ready)
{
	ADC_TypeDef *adc;
	uint32_t bits;
	int rc;
	int ack;

	adc = ulmk_mem_map_resource(ULMK_RESOURCE_ID_ADC1,
				    ULMK_PERM_READ | ULMK_PERM_WRITE);
	if (!adc) {
		return ULMK_ENOMEM;
	}
	hw->regs = adc;
	LL_ADC_SetCommonClock(ADC12_COMMON, LL_ADC_CLOCK_SYNC_PCLK_DIV2);
	LL_ADC_DisableDeepPowerDown(adc);
	LL_ADC_EnableInternalRegulator(adc);
	/* Regulator startup requires at least 10 us before enabling the ADC. */
	rc = ulmk_sleep_ms(1u);
	if (rc != ULMK_OK) {
		return rc;
	}
	LL_ADC_SetResolution(adc, LL_ADC_RESOLUTION_16B);
	LL_ADC_REG_SetDataTransferMode(adc, LL_ADC_REG_DMA_TRANSFER_LIMITED);
	LL_ADC_ClearFlag_ADRDY(adc);
	LL_ADC_EnableIT_ADRDY(adc);
	LL_ADC_Enable(adc);
	rc = ulmk_notif_wait_timeout(ready, 1u, &bits, ADC_READY_MS);
	LL_ADC_DisableIT_ADRDY(adc);
	if (rc == ULMK_OK && !LL_ADC_IsActiveFlag_ADRDY(adc)) {
		rc = ULMK_ETIMEOUT;
	}
	LL_ADC_ClearFlag_ADRDY(adc);
	ack = ulmk_irq_ack(ULMK_BOARD_IRQ_ADC);
	return rc != ULMK_OK ? rc : ack;
}
```

For a read the shared server calls `adc_hw_drain`, `adc_hw_configure`, then
`adc_hw_convert`, stopping on error. Reject a still-active old trigger,
discard a completed stale result, arm DMA **before** starting and return
the 16-bit sample only on success. The DMA service waits for its own IRQ
and returns bytes over IPC; `raw` is not a DMA destination.

<!-- example: witte_linum/drivers/adc/src/hardware.c#convert -->
```c
int adc_hw_drain(struct adc_hw *hw)
{
	ADC_TypeDef *adc = hw->regs;

	/* DMA timeout stops the stream, not the converter. Never arm a new
	 * destination while the previous trigger can still produce data. */
	if (LL_ADC_REG_IsConversionOngoing(adc)) {
		return ULMK_ETIMEOUT;
	}
	if (LL_ADC_IsActiveFlag_EOC(adc)) {
		(void)LL_ADC_REG_ReadConversionData32(adc);
	}
	return ULMK_OK;
}

int adc_hw_convert(struct adc_hw *hw, uint8_t n, uint16_t *out)
{
	ADC_TypeDef *adc = hw->regs;
	uint32_t channel;
	uint8_t raw[2];
	int ret;

	channel = __LL_ADC_DECIMAL_NB_TO_CHANNEL(g_pads[n].channel);
	LL_ADC_SetChannelPreselection(adc, channel);
	LL_ADC_SetChannelSamplingTime(adc, channel, LL_ADC_SAMPLINGTIME_810CYCLES_5);
	LL_ADC_REG_SetSequencerRanks(adc, LL_ADC_REG_RANK_1, channel);
	ret = dma_arm(ULMK_BOARD_DMA_SLOT_ADC,
		      LL_ADC_DMA_GetRegAddr(ADC1, LL_ADC_DMA_REG_REGULAR_DATA), NULL, 2u);
	if (ret != ULMK_OK) {
		return ret;
	}
	__DSB();
	LL_ADC_REG_StartConversion(adc);
	ret = dma_wait(ULMK_BOARD_DMA_SLOT_ADC, raw, 2u, ADC_DMA_WAIT_MS);
	if (ret == ULMK_OK) {
		*out = (uint16_t)raw[0] | ((uint16_t)raw[1] << 8);
	}
	return ret;
}
```

## Start the server before making the call

In `drivers/adc/src/server.c`, keep the endpoint `g_adc_ep` and notification
`ready_irq` for this single instance; index both if you add controllers.
Use `ADC_STACK_SIZE` of 2048 bytes here. The thread owns `hw` throughout
`adc_serve`. Report preparation to the waiting root, then enter the existing
loop with ten channels, 16-bit samples and no advertised voltage reference:

<!-- example: witte_linum/drivers/adc/src/server.c#entry -->
```c
static void adc_hw_entry(void *arg)
{
	static const ulmk_adc_caps_t caps = {
		.channels = ADC_CH_MAX, .resolution_bits = 16u,
	};
	ulmk_ep_t ep = (ulmk_ep_t)(uintptr_t)arg;
	struct adc_hw hw;

	if (!report_startup(ep, adc_prepare(&hw, ready_irq))) {
		ulmk_thread_exit();
	}
	adc_serve(ep, &hw, &caps);
}
```

Run this initializer **in the root**, not inside `adc_hw_entry`. Start DMA
and reserve its channel. Give the ADC server only the ADC1 mask and the
mapping and IRQ capabilities at creation. Release the endpoint and channel
on failed startup:

<!-- example: witte_linum/drivers/adc/src/server.c#start -->
```c
ulmk_tid_t adc_init(uint8_t n)
{
	ulmk_thread_attr_t attr = {0};
	ulmk_tid_t tid;
	ulmk_ep_t ep;
	int ret;

	if (n != 0u || g_adc_ep != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	if (dma_init() == ULMK_TID_INVALID) {
		return ULMK_TID_INVALID;
	}
	ret = dma_channel_open(ULMK_BOARD_DMA_SLOT_ADC, ULMK_BOARD_DMAMUX_ADC1,
			       DMA_FLAG_PSIZE_16 | DMA_FLAG_MSIZE_16);
	if (ret != ULMK_OK) {
		return ULMK_TID_INVALID;
	}

	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		dma_channel_close(ULMK_BOARD_DMA_SLOT_ADC);
		return ULMK_TID_INVALID;
	}
	attr.name = "adc";
	attr.entry = adc_hw_entry;
	attr.arg = (void *)(uintptr_t)ep;
	attr.priority = 2u;
	attr.stack_size = ADC_STACK_SIZE;
	attr.privilege = ULMK_PRIV_DRIVER;
	attr.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ;
	attr.resource_mask = ULMK_BOARD_RESOURCE(ADC1);
	tid = start_irq_driver(&attr, ep, ULMK_BOARD_IRQ_ADC, ULMK_BOARD_NVIC_ADC,
			       &ready_irq);
	if (tid == ULMK_TID_INVALID) {
		ulmk_ep_destroy(ep);
		dma_channel_close(ULMK_BOARD_DMA_SLOT_ADC);
		return tid;
	}
	g_adc_ep = ep;
	return tid;
}
```

`start_irq_driver` in `drivers/common/_startup.h` binds bit 0 using
`ulmk_irq_bind_hw`, enables the line, creates the thread and waits up to
100 ms for its startup reply. On a failed call it kills the thread; a
server reporting failure exits itself. The helper disables the line after
failed spawn or handshake and retains a bound notification: `irq_detach`
is not an unbind operation.

With `ULMK_USERSPACE_DRIVERS` enabled, expose the binding to the device
manager. The root calls `ulmk_device_manager_init(info)` once. Return real
IDs only after readiness; invalid instance and failed startup are distinct:

<!-- example: witte_linum/drivers/adc/src/server.c#binding -->
```c
int ulmk_start_adc(const struct ulmk_device_desc *desc, const ulmk_boot_info_t *info,
		   struct ulmk_device_binding *out)
{
	ulmk_tid_t tid;

	(void)info;
	if (desc->instance != 0u) {
		return ULMK_EINVAL;
	}
	tid = adc_init(desc->instance);
	if (tid == ULMK_TID_INVALID) {
		return ULMK_ESRCH;
	}
	out->server = tid;
	out->ep = g_adc_ep;
	return ULMK_OK;
}
```

The TC275 also serves `/dev/adc0`, but uses a VADC result interrupt and
checks a channel configuration call before publishing. Neither a DMA
server nor a particular startup message is part of the ADC class contract.

## Define the message before touching registers

For the Linum flash, expose JEDEC identification and flash reads, not a
general SPI bus. In `/ulmk-devices` use `ulmk,custom` without `ulmk,class`:

<!-- example: witte_linum/dts/board.dts#qspi-device -->
```dts
		qspi0 {
			compatible = "ulmk,qspi";
			ulmk,custom;
			ulmk,path = "/dev/qspi0";
			ulmk,depends-on = "base";
			ulmk,resources = "QSPI";
		};
```

Select `qspi0` in `components/board_qspi_jedec/CMakeLists.txt`. The binding
`qspi=CUSTOM` maps to `ulmk_start_qspi`, which requires the CUSTOM flag and
class `NONE`. `start_flash` creates a driver thread with the QSPI mask,
`ULMK_CAP_MAP_PERIPH` and `ULMK_CAP_IRQ`. The root sends `OPEN` on a private
startup endpoint. `open_flash` maps the controller, requests pads via pinmux
and binds IRQ 5 (NVIC 92) to notification bit 0. Publish only on success.
Subsequent opens reuse that server; `close_flash` returns `ULMK_OK`.

In `drivers/qspi/src/server.c` connect the callbacks to **one** generic
loop. Keep decoding and reply packing in `qspi_internal.h`. The compatibility
client uses the same [commands and codec](../reference/index.md#linum-quadspi).

<!-- example: witte_linum/drivers/qspi/src/server.c#custom -->
```c
static int read_flash(void *ctx, uint32_t req, uint32_t *args, uint32_t count)
{
	struct qspi_status status = { 0 };
	uint8_t data[QSPI_XFER_MAX];
	uint32_t value;
	uint32_t len;
	int rc;

	(void)ctx;
	if (!g_qspi_ep) {
		return ULMK_ESRCH;
	}
	rc = qspi_decode(req, args, count, &value, &len);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = qspi_hw_read(req == QSPI_IOCTL_READ, value, data, len, QSPI_WAIT_MS, &status);
	qspi_pack_reply(args, req, rc, data, len, status.sr, status.cr);
	return rc;
}

static void qspi_server(void *arg)
{
	static const struct ulmk_dev_ops ops = {
		.open = open_flash,
		.close = close_flash,
		.ioctl = read_flash,
	};

	ulmk_dev_serve((ulmk_ep_t)arg, &ops, NULL);
}
```

## Complete the request on the server

After manager startup the JEDEC root opens `/dev/qspi0` and calls
`ulmk_ioctl(&flash, QSPI_IOCTL_JEDEC, args, 4u)`. Its callback validates the
request, wakes the flash and reads three bytes with `0x9F`. Check completion,
errors and FIFO count before consuming data. Return status and diagnostics
even on transfer failure. The root accepts manufacturers `EF`, `C2` or `C8`;
`QSPI: TC OK` alone does not identify the flash.

From `ulmk/` on the host build one image at a time. The second Linum build
replaces the first; retain each ELF separately if needed.

```bash
build_port() {
    python3 tools/dev.py build --board "../ulmk_boards/$1" --clean \
        --no-components --component "$2"
}
build_port witte_linum board_adc_scan
build_port tc275_lite board_adc_pot
build_port witte_linum board_qspi_jedec
```

Build success proves linkage only. On an authorized bench verify two
complete `ch0=` through `ch9=` scans and change one known, electrically
safe input. On TC275 turn the potentiometer and check that `pot raw=`
changes. `ADC scan init failed` points to open/capabilities; `ADC scan fail
ch` identifies a conversion failure. If the manager itself fails, the root
exits before the banner: check `base`, DMA allocation and the `ADRDY`
handshake. Do not repeat manager startup after a partial failure.

## Test the IPC format without a board

Run from `ulmk_boards/` on the host with `ulmk` and `ulmk_userspace_drivers`
alongside it and both vendors' dependencies installed. First test the ADC
class with simulated hardware, then the board bindings with mocked syscalls:

```bash
docker run --rm --network none --tmpfs /tmp:exec \
  -v "$PWD:/ulmk_boards:ro" -v "$PWD/../ulmk:/ulmk:ro" \
  -v "$PWD/../ulmk_userspace_drivers:/ulmk_userspace_drivers:ro" \
  -w /ulmk_userspace_drivers/tests/conformance ulipe-microkernel:dev \
  sh -ec 'make -C adc gen_config run && make -C gpio gen_config bindings'
```

Expect `ADC: client/server IPC, concurrent readers, late conversions and limits PASS`
and `DTS -> DM -> GPIO/UART/ADC: three servers, three endpoints PASS` twice,
once per kit. The Linum test exercises the actual backend against simulated
registers: timeout preserves the previous sample, an active conversion blocks
another trigger, and after draining a late result the next read yields `0xabcd`.

For the BSP suites run `bash tests/run-docker.sh` from the same directory.
To isolate one, append its name, e.g. `bash tests/run-docker.sh linum_transfers`.

- `ipc_codecs`: real clients and simulated endpoints. Linum also runs
  I²C dispatch with a mock hardware phase.
- `board_start`, `hil_sessions`: clocks, resource probes,
  timer maps and sleep rounding. HIL sessions
  use temporary fixtures, not a physical probe.
- `tc275_transfers`: CAN, GPIO,
  scanner errors and the throttle demo's ADC failure policy.
- `linum_transfers`: DMA, QSPI
  lengths 12/13/16, short FIFO, timeout, abort and recovery.
- `portable`: build the servers
  in `../ulmk_userspace_drivers/classes/pwm/` and `classes/i2c/`
  with each board's controller backends. Both wait for a startup
  reply before publishing the endpoint. One codec per class does not imply
  identical hardware limits. Verify IRQs, cache and timing on the boards.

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

For a latency-critical exception, see the TC275 timer demo.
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
