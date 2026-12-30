/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <ulmk/microkernel.h>
#include <i2c/_protocol.h>
#include <I2c/Std/IfxI2c.h>

static Ifx_I2C controller;
static jmp_buf root_exit;
static const ulmk_boot_info_t boot;
static bool started;
static bool opened;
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

int ulmk_device_manager_init(const ulmk_boot_info_t *info)
{
	assert(info == &boot && !started);
	started = true;
	return ULMK_OK;
}

int ulmk_device_open(const char *path, ulmk_dev_t *dev)
{
	assert(started && !opened && !strcmp(path, "/dev/i2c0"));
	opened = true;
	*dev = (ulmk_dev_t){
		.ep = 4u, .class = ULMK_DEV_CLASS_I2C, .flags = ULMK_DEV_F_PURE,
	};
	return ULMK_OK;
}

int test_call(ulmk_ep_t ep, ulmk_msg_t *msg)
{
	struct i2c_bus bus = { .controller = (void *)&controller, .notif = 2u, .irq = 7u };
	struct i2c_request req;

	assert(opened && ep == 4u && msg->label == 4u && !msg->words[1]);
	assert(i2c_unpack_request(msg, &req) == ULMK_OK && !req.wlen && !req.rlen);
	assert(req.addr7 == last_probe + 1 && req.addr7 <= 0x51);
	assert(acks == last_probe);
	last_probe = req.addr7;
	i2c_pack_status(msg, i2c_hw_phase(&bus, req.addr7, NULL, 0u, false));
	return ULMK_OK;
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
		ulmk_root_thread(&boot);
	}
	assert(last_probe == 0x51u && acks == last_probe);
	assert(found == 1 && skipped == 46 && timeouts == 1);
	puts("I2C scanner: PASS");
	return 0;
}
