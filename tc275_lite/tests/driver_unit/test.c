/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <adc.h>
#include <asclin.h>
#include <pinmux.h>

Ifx_P fake_port;
int clock_stuck;

struct command {
	ulmk_msg_t request;
	int status;
	uint32_t value;
};

static Ifx_ASCLIN uart;
static Ifx_VADC vadc;
static ulmk_thread_attr_t server;
static jmp_buf done;
static const struct command *script;
static size_t count;
static size_t step;
static unsigned int waits;
static unsigned int maps;
static unsigned int pads;
static unsigned int ack;
static unsigned int bound;
static unsigned int enabled;
static unsigned int fail_irq;
static unsigned int fail_bind;
static int spawn_result = 9;
static unsigned int kills;
static bool fail_map;
static bool running;
static int call_error;
static ulmk_msg_t last;

static void run(const struct command *commands, size_t n)
{
	script = commands;
	count = n;
	step = 0;
	waits = 0;
	ack = 0;
	maps = 0;
	pads = 0;
	running = true;
	if (!setjmp(done)) {
		server.entry(server.arg);
		abort();
	}
	running = false;
	assert(step == count);
}

static int map(uintptr_t addr, uintptr_t size)
{
	assert(running);
	maps++;
	if (fail_map) {
		fail_map = false;
		return ULMK_EPERM;
	}
	if (addr == ULMK_DT_VADC_BASE) {
		assert(size == ULMK_DT_VADC_SIZE);
		return (uintptr_t)&vadc;
	}
	if (addr == ULMK_DT_ASCLIN0_BASE) {
		assert(size == ULMK_DT_ASCLIN0_SIZE);
		return (uintptr_t)&uart;
	}
	assert(addr == (uintptr_t)&fake_port && size == ULMK_DT_P14_SIZE);
	return addr;
}

static int irq(int nr, uintptr_t line, uintptr_t b, uintptr_t c, uintptr_t d)
{
	unsigned int mask = 1u << line;

	switch (nr) {
	case ULMK_SYS_IRQ_BIND_HW:
		assert(!(bound & mask) && b == 7);
		assert((line == 3 && c == 0 && d == ULMK_BOARD_SRC_ASCLIN0_TX) ||
		       (line == 4 && c == 1 && d == ULMK_BOARD_SRC_ASCLIN0_RX) ||
		       (line == 5 && c == 0 && d == ULMK_BOARD_SRC_VADC_G0_SR0));
		if (line == fail_bind) {
			return ULMK_ENOSPC;
		}
		bound |= mask;
		break;
	case ULMK_SYS_IRQ_ENABLE:
		assert(bound & mask);
		if (line == fail_irq) {
			return ULMK_EPERM;
		}
		enabled |= mask;
		break;
	case ULMK_SYS_IRQ_DISABLE:
		enabled &= ~mask;
		break;
	case ULMK_SYS_IRQ_ACK:
		assert(enabled & mask);
		ack++;
		if (line == 5) {
			assert(vadc.G[0].REFCLR.U == 1);
			vadc.G[0].REFCLR.U = 0;
		} else {
			assert(!uart.FLAGSENABLE.B.TFLE && !uart.FLAGSENABLE.B.RFLE);
			if (line == 4 && step == 3) {
				uart.RXFIFOCON.B.FILL = 1; /* byte before enable */
				uart.RXDATA.U = 0x81;
			}
		}
		break;
	default:
		abort();
	}
	return ULMK_OK;
}

static int adc_wait(void)
{
	Ifx_VADC_G *g = &vadc.G[0];

	assert(g->RCR[0].B.SRGEN && g->ICLASS[0].B.STCS == 5);
	assert(!g->REFCLR.U);
	/* The late sample must be drained before the next TREV. */
	assert(g->QMR0.B.TREV == (waits != 3));
	g->QMR0.B.TREV = 0;
	if (waits == 2) {
		return ULMK_ETIMEOUT;
	}
	g->RES[0].B.VF = waits != 5;
	g->RES[0].B.RESULT = waits == 1 ? 0 : waits == 3 ? 1234 : 4095;
	return ULMK_OK;
}

static int wait_event(int nr, uintptr_t notif, uintptr_t mask, uint32_t *bits, uintptr_t ms)
{
	assert(notif == 7);
	*bits = mask;
	waits++;
	if (nr == ULMK_SYS_NOTIF_WAIT_TIMEOUT) {
		assert(ms == 10 && mask == 1);
		return adc_wait();
	}
	if (mask == 1) {
		assert(uart.FLAGSENABLE.B.TFLE && uart.TXFIFOCON.B.FILL == 16);
		if (step == 2) {
			uart.TXFIFOCON.B.FILL = 15;
		}
	} else {
		assert(mask == 2 && uart.FLAGSENABLE.B.RFLE);
		if (step == 5) {
			return ULMK_ECANCELED;
		}
		/* TC275 HIL: a single byte after arming must trigger RFL. */
		assert(step == 6 && !uart.RXFIFOCON.B.FILL);
		uart.RXDATA.U = 0xa5;
		uart.RXFIFOCON.B.FILL = 1;
		assert(uart.RXFIFOCON.B.FILL > uart.RXFIFOCON.B.INTLEVEL);
	}
	return ULMK_OK;
}

static int receive(ulmk_msg_t *msg, ulmk_tid_t *sender)
{
	if (step == count) {
		longjmp(done, 1);
	}
	if (!strcmp(server.name, "asclin") && !clock_stuck) {
		assert(uart.TXFIFOCON.B.INW == 1 && uart.RXFIFOCON.B.OUTW == 1);
		if (!step) {
			assert(uart.TXFIFOCON.U == 0xf42 && uart.RXFIFOCON.B.ENI);
			assert(uart.BRG.B.NUMERATOR == 28 && uart.BRG.B.DENOMINATOR == 3072);
			uart.TXFIFOCON.B.FILL = 16;
		}
		if (step == 4) {
			uart.RXFIFOCON.B.FILL = 0;
		}
	}
	*msg = script[step].request;
	*sender = 91;
	return ULMK_OK;
}

static int call(ulmk_msg_t *msg)
{
	last = *msg;
	if (running) {
		assert(!strcmp(server.name, "asclin") && msg->label == 1);
		assert(msg->words[0] == 0xe00 + pads && pads < 2);
		assert(msg->words[1] == !pads && msg->words[2] == pads);
		assert(msg->words[3] == (pads ? 0u : 2u));
		pads++;
	}
	*msg = (ulmk_msg_t){ .words = { (uint32_t)call_error, 0xab } };
	return ULMK_OK;
}

int mock_trap(int nr, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{
	ulmk_msg_t *msg = (ulmk_msg_t *)b;

	switch (nr) {
	case ULMK_SYS_EP_CREATE:
		return 8;
	case ULMK_SYS_NOTIF_CREATE:
		return 7;
	case ULMK_SYS_EP_DESTROY:
		assert(a == 8);
		return ULMK_OK;
	case ULMK_SYS_NOTIF_DESTROY:
		assert(a == 7);
		return ULMK_OK;
	case ULMK_SYS_THREAD_SPAWN:
		server = *(ulmk_thread_attr_t *)a;
		assert(server.privilege == ULMK_PRIV_DRIVER && server.resource_mask);
		return spawn_result;
	case ULMK_SYS_THREAD_KILL:
		assert(a == 9);
		kills++;
		return ULMK_OK;
	case ULMK_SYS_MMAP:
		assert(d == ULMK_MMAP_PERIPH && c == (ULMK_PERM_READ | ULMK_PERM_WRITE));
		return map(a, b);
	case ULMK_SYS_NOTIF_POLL:
		assert(a == 7 && (b == 1 || b == 2));
		return 0;
	case ULMK_SYS_NOTIF_WAIT:
	case ULMK_SYS_NOTIF_WAIT_TIMEOUT:
		return wait_event(nr, a, b, (uint32_t *)c, d);
	case ULMK_SYS_EP_RECV:
		assert(a == 8);
		return receive(msg, (ulmk_tid_t *)c);
	case ULMK_SYS_EP_REPLY:
		assert(a == 91 && !msg->label);
		assert((int32_t)msg->words[0] == script[step].status);
		assert(msg->words[1] == script[step].value);
		if (!strcmp(server.name, "asclin") && step == 1) {
			assert(!uart.TXDATA.U);
		}
		step++;
		return ULMK_OK;
	case ULMK_SYS_EP_CALL:
		assert(a == 8);
		return call(msg);
	default:
		return irq(nr, a, b, c, d);
	}
}

static void test_pinmux(void)
{
	const struct command commands[] = {
		{ { 1, { 0x10e00 } }, ULMK_EINVAL, 0 },
		{ { 1, { 0xe10 } }, ULMK_EINVAL, 0 },
		{ { 1, { 0xe00, 1, 0, 8 } }, ULMK_EINVAL, 0 },
		{ { 1, { 0xe00, 0, 0, 1 } }, ULMK_EINVAL, 0 },
		{ { 1, { 0xe00, 1, 0, 0x200 } }, ULMK_EINVAL, 0 },
		{ { 2, { 0xe00, 2 } }, ULMK_EINVAL, 0 },
		{ { 1, { 0xe00, 1, 0, 0x106 } }, ULMK_OK, 0 },
		{ { 1, { 0xe01, 0, 1 } }, ULMK_OK, 0 },
		{ { 2, { 0xe00, 0 } }, ULMK_OK, 0 },
		{ { 3, { 0xe01 } }, ULMK_OK, 1 }
	};
	pinmux_cfg_t cfg = { 14, 0, 1, 0, 6, 1 };

	assert(!pinmux_started(0) && !pinmux_init(1));
	spawn_result = ULMK_EPERM;
	assert(!pinmux_init(0) && !pinmux_started(0));
	spawn_result = 9;
	assert(pinmux_init(0) == 9 && pinmux_started(0));
	assert(!pinmux_init(0) && !pinmux_started(1));
	assert(pinmux_config(0, &cfg) == ULMK_OK);
	assert(last.label == 1 && last.words[0] == 0xe00 && last.words[3] == 0x106);
	fake_port.IN.U = 2;
	fake_port.IOCR0.U = 0x98760000;
	run(commands, sizeof(commands) / sizeof(*commands));
	assert(maps == 1 && fake_port.OMR.U == 0x10000 && fake_port.IOCR0.U == 0x987610f0);
	puts("TC275 pinmux PASS");
}

static void test_uart(void)
{
	const struct command commands[] = {
		{ { 1, { 0x100 } }, ULMK_EINVAL, 0 },
		{ { 1, { 0xff } }, ULMK_ETIMEOUT, 0 },
		{ { 1, { 0x55 } }, ULMK_OK, 0 },
		{ { 2, { 0 } }, ULMK_OK, 0x81 },
		{ { 3, { 0 } }, ULMK_ETIMEOUT, 0 },
		{ { 2, { 0 } }, ULMK_ECANCELED, 0 },
		{ { 2, { 0 } }, ULMK_OK, 0xa5 },
		{ { 4, { 0 } }, ULMK_EINVAL, 0 },
		{ { 4, { 57600 } }, ULMK_OK, 0 }
	};
	const struct command failure = { { 0, { 0 } }, ULMK_ETIMEOUT, 0 };
	uint8_t byte = 0x12;

	assert(!asclin_init(0, NULL, 115200, 0));
	fail_bind = 4;
	assert(!asclin_init(0, NULL, 115200, 200000000));
	assert(asclin_tx_byte(0, 1) == ULMK_ESRCH);
	fail_bind = 0;
	fail_irq = 4;
	assert(!asclin_init(0, NULL, 115200, 200000000) && !enabled);
	fail_irq = 0;
	spawn_result = ULMK_EPERM;
	assert(!asclin_init(0, NULL, 115200, 200000000) && !enabled);
	spawn_result = 9;
	call_error = ULMK_ETIMEOUT;
	assert(!asclin_init(0, NULL, 115200, 200000000) && !enabled);
	assert(kills == 1 && asclin_tx_byte(0, 1) == ULMK_ESRCH);
	call_error = 0;
	assert(asclin_init(0, NULL, 115200, 200000000) == 9);
	assert(last.label == 0);
	assert(asclin_tx_byte(0, 0xaa) == ULMK_OK && last.label == 1 && last.words[0] == 0xaa);
	call_error = ULMK_ETIMEOUT;
	assert(asclin_rx_byte_nb(0, &byte) == ULMK_ETIMEOUT && byte == 0x12);
	call_error = 0;
	assert(asclin_rx_byte(0, &byte) == ULMK_OK && last.label == 2 && byte == 0xab);
	clock_stuck = 1;
	run(&failure, 1);
	clock_stuck = 0;
	run(commands, sizeof(commands) / sizeof(*commands));
	assert(maps == 1 && pads == 2 && waits == 4 && ack == 10);
	assert(uart.TXDATA.U == 0x55 && uart.BRG.B.NUMERATOR == 14);
	puts("TC275 ASCLIN PASS");
}

static void test_adc(void)
{
	const struct command commands[] = {
		{ { 2, { 0x100, 0 } }, ULMK_EINVAL, 0 },
		{ { 2, { 0, 1 } }, ULMK_EINVAL, 0 },
		{ { 1, { 0, 0 } }, ULMK_ENOMEM, 0 },
		{ { 1, { 0, 0 } }, ULMK_OK, 0 },
		{ { 2, { 0, 0 } }, ULMK_OK, 0 },
		{ { 2, { 0, 0 } }, ULMK_ETIMEOUT, 0 },
		{ { 2, { 0, 0 } }, ULMK_OK, 4095 },
		{ { 2, { 0, 0 } }, ULMK_ETIMEOUT, 0 }
	};
	uint16_t sample = 42;

	fail_bind = 5;
	assert(!adc_init(0) && adc_config(0) == ULMK_ESRCH);
	fail_bind = 0;
	fail_irq = 5;
	assert(!adc_init(0) && adc_config(0) == ULMK_ESRCH);
	fail_irq = 0;
	spawn_result = ULMK_EPERM;
	assert(!adc_init(0) && !(enabled & (1u << 5)));
	spawn_result = 9;
	call_error = ULMK_ENOMEM;
	assert(!adc_init(0) && !(enabled & (1u << 5)) && kills == 2);
	assert(adc_config(0) == ULMK_ESRCH);
	call_error = 0;
	assert(adc_init(0) == 9 && !adc_init(0));
	assert(last.label == 1);
	assert(adc_config(0) == ULMK_OK && last.label == 1);
	call_error = ULMK_ETIMEOUT;
	assert(adc_read(0, &sample) == ULMK_ETIMEOUT && sample == 42);
	call_error = 0;
	assert(adc_read(0, &sample) == ULMK_OK && sample == 0xab);
	assert(last.label == 2 && !last.words[0] && !last.words[1]);
	fail_map = true;
	run(commands, sizeof(commands) / sizeof(*commands));
	assert(maps == 2 && waits == 5 && ack == 8);
	puts("TC275 VADC PASS");
}

int main(void)
{
	test_pinmux();
	test_uart();
	test_adc();
	return 0;
}
