/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <ulmk/microkernel.h>
#include <I2c/Std/IfxI2c.h>

static Ifx_I2C controller;
static jmp_buf root_exit;
static uint32_t acks;
static uint32_t last_probe;
static uint32_t found;
static uint32_t skipped;
static uint32_t timeouts;

static int wait_done(ulmk_notif_t n, uint32_t mask, uint32_t *bits, uint32_t ms)
{
	assert(n == 2u && mask == 1u && ms == 5u);
	assert(controller.TXD.U == last_probe << 1);
	if (last_probe == 0x51u) {
		return ULMK_ETIMEOUT;
	}
	if (last_probe == 0x50u) {
		controller.PIRQSS.B.TX_END = 1u;
	} else {
		controller.PIRQSS.B.NACK = 1u;
	}
	*bits = 1u;
	return ULMK_OK;
}

static int ack_irq(uint8_t irq)
{
	assert(irq == 7u && controller.PIRQSC.U && controller.RUNCTRL.U);
	controller.PIRQSS.U = 0u;
	acks++;
	return ULMK_OK;
}

#define ulmk_irq_ack ack_irq
#define ulmk_notif_poll(n, mask) 0u
#define ulmk_notif_wait_timeout wait_done
#define ulmk_thread_exit() longjmp(root_exit, 1)
#include <drivers/i2c/src/hardware.c>
#include <components/board_i2c_scanner/src/root_thread.c>

ulmk_tid_t i2c_init(uint8_t n, uint32_t hz)
{
	assert(n == 0 && hz == ULMK_BOARD_I2C0_BITRATE_HZ);
	return 4u;
}

int i2c_probe(uint8_t n, uint8_t addr)
{
	struct i2c_bus bus = { .controller = (void *)&controller, .notif = 2u, .irq = 7u };

	assert(n == 0 && addr == last_probe + 1 && addr <= 0x51);
	assert(acks == last_probe);
	last_probe = addr;
	return i2c_hw_phase(&bus, addr, NULL, 0u, false);
}

void board_services_init(const ulmk_boot_info_t *info)
{
	(void)info;
}

void board_console_putc(char c)
{
	(void)c;
}

void board_console_puts(const char *text)
{
	skipped += !strcmp(text, ".. ");
	timeouts += !strcmp(text, "TO ");
}

void board_console_printf(const char *format, ...)
{
	va_list args;

	va_start(args, format);
	if (strstr(format, "found")) {
		found = va_arg(args, unsigned int);
	}
	va_end(args);
}

int main(void)
{
	if (!setjmp(root_exit)) {
		ulmk_root_thread(NULL);
	}
	assert(last_probe == 0x51u && acks == last_probe);
	assert(found == 1 && skipped == 46 && timeouts == 1);
	puts("I2C scanner: PASS");
	return 0;
}
