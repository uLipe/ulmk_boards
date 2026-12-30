/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include "board_ll.h"

#undef __DMB
#define __DMB() __atomic_thread_fence(__ATOMIC_SEQ_CST)
#include <drivers/can/src/hardware.c>
#include <drivers/can/src/server.c>
#include <can/server.c>
#include "devices.inc"

int ulmk_start_base(const struct ulmk_device_desc *desc,
		    const ulmk_boot_info_t *info, struct ulmk_device_binding *out)
{
	(void)desc;
	(void)info;
	(void)out;
	abort();
}

static FDCAN_GlobalTypeDef regs[2];
static struct can_filter filters[CAN_MAX];
static uint32_t ram[2 * RAM_STRIDE_WORDS];
static uint32_t pending;
static uint32_t waits;
static uint32_t index_now;
static int startup_status;
static jmp_buf ready;
static ulmk_msg_t startup_reply;

enum event {
	TX,
	RX,
	RX_TX,
	STALE,
	RX_TIMEOUT,
	BUS_OFF,
};

static enum event events[3];

int gpio_config(uint8_t n, uint16_t pin, uint32_t dir, uint32_t pull)
{
	assert(!n && pin && dir == GPIO_DIR_OUT && !pull);
	return startup_status;
}

int gpio_set(uint8_t n, uint16_t pin, int value)
{
	assert(!n && pin && !value);
	return ULMK_OK;
}

int pinmux_config(uint8_t n, const pinmux_cfg_t *cfg)
{
	assert(!n && cfg->alt == 9u && cfg->port == (index_now ? 1u : 7u));
	if (cfg->dir == PINMUX_DIR_OUT) {
		assert(cfg->pin == 13u);
	} else {
		assert(cfg->pin == (index_now ? 12u : 14u) && cfg->pull == PINMUX_PULL_UP);
	}
	return ULMK_OK;
}

static int event_irq(uint32_t ms)
{
	FDCAN_GlobalTypeDef *fd = &regs[index_now];
	uint32_t *rx = ram + index_now * RAM_STRIDE_WORDS + RX_OFFSET_WORDS;
	enum event event;

	assert(waits < 3u);
	if (ms) {
		assert(ms == 20u && !pending && fd->TXBAR == 1u);
		assert(fd->IE == (FDCAN_IE_TCE | FDCAN_IE_BOE));
		fd->TXBAR = 0u;
		fd->TXBTO = 0u;
		fd->TXBRP = 1u;
	} else {
		assert(fd->IE & FDCAN_IE_RF0NE);
	}
	event = events[waits++];
	if (event == RX || event == RX_TX || event == RX_TIMEOUT) {
		fd->IR = FDCAN_IR_RF0N;
		fd->RXF0S = 1u;
		rx[0] = 0x123u << 18;
		rx[1] = 4u << 16;
		rx[2] = 0x4eca0201u;
	}
	switch (event) {
	case RX_TX:
	case TX:
		fd->TXBTO = 1u;
		fd->TXBRP = 0u;
		fd->IR |= FDCAN_IR_TC;
		break;
	case RX:
		break;
	case STALE:
		fd->IR = FDCAN_IR_TC;
		assert(!fd->TXBTO || !ms);
		break;
	case RX_TIMEOUT:
		return ULMK_ETIMEOUT;
	case BUS_OFF:
		fd->IR = FDCAN_IR_BO;
		fd->PSR = FDCAN_PSR_BO;
		break;
	}
	return ULMK_OK;
}

static uint32_t start_syscall(uint32_t nr, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{
	const ulmk_thread_attr_t *attr = (const ulmk_thread_attr_t *)a;
	uint64_t resources = ULMK_BOARD_RESOURCE(CAN_RAM);

	switch (nr) {
	case ULMK_SYS_EP_CREATE:
		return 2u + index_now;
	case ULMK_SYS_NOTIF_CREATE:
		return 4u + index_now;
	case ULMK_SYS_IRQ_BIND_HW:
		assert(a == 12u + index_now && b == 4u + index_now && !c);
		assert(d == ULMK_BOARD_NVIC_SRC(19u + index_now));
		return ULMK_OK;
	case ULMK_SYS_THREAD_SPAWN:
		resources |= index_now ? ULMK_BOARD_RESOURCE(FDCAN2) : ULMK_BOARD_RESOURCE(FDCAN1);
		assert(attr->resource_mask == resources && attr->entry == can_server);
		assert(ulmk_devices[index_now + 1u].resources == attr->resource_mask);
		return 6u + index_now;
	case ULMK_SYS_EP_CALL_TIMEOUT:
		assert(!g_can_eps[index_now] && c == 100u);
		if (setjmp(ready) == 0) {
			can_server(&instances[index_now]);
			abort();
		}
		*(ulmk_msg_t *)b = startup_reply;
		return ULMK_OK;
	case ULMK_SYS_EP_DESTROY:
	case ULMK_SYS_IRQ_ENABLE:
	case ULMK_SYS_IRQ_DISABLE:
		return ULMK_OK;
	case ULMK_SYS_MMAP:
		assert(!b && d == ULMK_MMAP_RESOURCE && c == (ULMK_PERM_READ | ULMK_PERM_WRITE));
		if (a == ULMK_RESOURCE_ID_CAN_RAM) {
			return (uintptr_t)ram;
		}
		assert(a == (index_now ? ULMK_RESOURCE_ID_FDCAN2 : ULMK_RESOURCE_ID_FDCAN1));
		return (uintptr_t)&regs[index_now];
	default:
		abort();
	}
}

uint32_t test_syscall(uint32_t nr, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{
	ulmk_msg_t reply = {0};
	ulmk_msg_t *msg = (ulmk_msg_t *)b;
	int rc;

	switch (nr) {
	case ULMK_SYS_EP_RECV:
		assert(a == 2u + index_now);
		*(ulmk_tid_t *)c = 1u;
		*msg = (ulmk_msg_t){0};
		return ULMK_OK;
	case ULMK_SYS_EP_REPLY:
		assert(a == 1u && can_status(msg, NULL) == startup_status);
		startup_reply = *msg;
		longjmp(ready, 1);
	case ULMK_SYS_EP_CALL:
		assert(a == g_can_eps[index_now]);
		dispatch(&instances[index_now], &filters[index_now], msg, &reply);
		*msg = reply;
		return ULMK_OK;
	case ULMK_SYS_IRQ_ACK:
		assert(a == 12u + index_now);
		regs[index_now].IR = 0u;
		if (!regs[index_now].RXF0A) {
			regs[index_now].RXF0S = 0u;
			regs[index_now].RXF0A = UINT32_MAX;
		}
		return ULMK_OK;
	case ULMK_SYS_NOTIF_POLL:
		assert(a == 4u + index_now && b == 1u);
		assert(!regs[index_now].IR && !regs[index_now].TXBAR);
		rc = pending;
		pending = 0u;
		return rc;
	case ULMK_SYS_NOTIF_WAIT:
	case ULMK_SYS_NOTIF_WAIT_TIMEOUT:
		assert(a == 4u + index_now && b == 1u);
		return event_irq(d);
	default:
		return start_syscall(nr, a, b, c, d);
	}
}

static ulmk_dev_t start(uint8_t n)
{
	const ulmk_boot_info_t info = {0};
	const struct ulmk_device_desc *desc = &ulmk_devices[n + 1u];
	struct ulmk_device_binding binding = {0};
	ulmk_dev_t dev = { .class = ULMK_DEV_CLASS_CAN, .flags = ULMK_DEV_F_PURE };

	index_now = n;
	assert(ulmk_device_count == 3u && desc->instance == n);
	assert(!strcmp(desc->path, n ? "/dev/can1" : "/dev/can0"));
	startup_status = ULMK_EPERM;
	assert(desc->start(desc, &info, &binding) == ULMK_ESRCH);
	assert(!binding.ep && !binding.server && !g_can_eps[n]);
	startup_status = ULMK_OK;
	assert(desc->start(desc, &info, &binding) == ULMK_OK);
	assert(binding.ep == 2u + n && binding.server == 6u + n);
	assert(regs[n].TXBTIE == 1u && (regs[n].IE & FDCAN_IE_TCE));
	assert(regs[n].SIDFC == (1u << 16) + n * RAM_STRIDE_WORDS * 4u);
	assert(!(regs[n].CCCR & (FDCAN_CCCR_INIT | FDCAN_CCCR_TEST)));
	regs[n].IR = 0u;
	regs[n].RXF0A = UINT32_MAX; /* Only an explicit write of index 0 frees FIFO 0. */
	dev.ep = binding.ep;
	return dev;
}

static void check_tx(const ulmk_dev_t *dev)
{
	ulmk_can_frame_t tx = { .id = 0x123u, .dlc = 4u, .data = { 1, 2, 0xca, 0x4e } };
	ulmk_can_frame_t rx;

	index_now = 0u;
	events[0] = RX_TX;
	assert(ulmk_can_send(dev, &tx) == ULMK_OK && waits == 1u);
	assert(regs[0].IE & FDCAN_IE_RF0NE);
	assert(ram[TX_OFFSET_WORDS] == 0x123u << 18 && ram[TX_OFFSET_WORDS + 2u] == 0x4eca0201u);
	assert(ulmk_can_recv(dev, &rx) == ULMK_OK && waits == 1u);
	assert(rx.id == tx.id && rx.dlc == 4u && !memcmp(rx.data, tx.data, 4u));
	assert(!regs[0].RXF0S);
	waits = 0u;
	events[0] = RX_TIMEOUT;
	assert(ulmk_can_send(dev, &tx) == ULMK_ETIMEOUT && waits == 1u);
	assert(regs[0].IE & FDCAN_IE_RF0NE);
	assert(ulmk_can_recv(dev, &rx) == ULMK_OK && waits == 1u);
	assert(!regs[0].RXF0S && rx.id == tx.id);
	tx.id++;
	assert(ulmk_can_send(dev, &tx) == ULMK_ETIMEOUT && waits == 1u);
	assert(ram[TX_OFFSET_WORDS] == 0x123u << 18);
	regs[0].TXBRP = 0u;
	regs[0].TXBTO = 1u;
	regs[0].IR = FDCAN_IR_TC;
	pending = 1u;
	events[1] = TX;
	assert(ulmk_can_send(dev, &tx) == ULMK_OK && waits == 2u);
	waits = 0u;
	events[0] = STALE;
	assert(ulmk_can_send(dev, &tx) == ULMK_ECANCELED && waits == 1u);
	regs[0].TXBRP = 0u;
	waits = 0u;
	events[0] = BUS_OFF;
	assert(ulmk_can_send(dev, &tx) == ULMK_ECANCELED);
	assert(regs[0].IE & FDCAN_IE_RF0NE);
}

static void check_rx(const ulmk_dev_t *dev)
{
	ulmk_can_frame_t rx;

	index_now = 1u;
	waits = 0u;
	regs[1].RXF0S = 1u;
	ram[RAM_STRIDE_WORDS + RX_OFFSET_WORDS] = 0x321u << 18;
	assert(ulmk_can_set_filter(dev, 0x120u, 0x7f0u) == ULMK_OK);
	assert(ram[RAM_STRIDE_WORDS] == 0x892007f0u && ram[0] == 0x88000000u);
	events[0] = STALE;
	events[1] = RX;
	assert(ulmk_can_recv(dev, &rx) == ULMK_OK && waits == 2u);
	assert(rx.id == 0x123u && rx.dlc == 4u && rx.data[3] == 0x4eu);
}

int main(void)
{
	ulmk_dev_t first = start(0u);
	ulmk_dev_t second = start(1u);

	check_tx(&first);
	check_rx(&second);
	puts("FDCAN READY, endpoints, TX completion and RX filter: PASS");
	return 0;
}
