/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <gpio.h>
#include "drivers/can/src/can_internal.h"
#include "drivers/common/_gpio_port.h"
#include "drivers/common/_scalar.h"
#include "drivers/common/_startup.h"
#include "drivers/gpio/src/_hardware.h"
#include "drivers/gpio/src/gpio_internal.h"
#include "drivers/pinmux/src/_hardware.h"
#include "drivers/pinmux/src/pinmux_internal.h"
#include "drivers/uart/src/_hardware.h"

ulmk_ep_t g_pinmux_eps[ULMK_BOARD_PINMUX_MAX];
static USART_TypeDef usart;
static GPIO_TypeDef port_k;
static unsigned maps;
static unsigned binds;
static unsigned kills;
static unsigned disables;
static unsigned destroys;
static int fail;

uint32_t test_syscall(uint32_t nr, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{
	ulmk_msg_t *msg = (ulmk_msg_t *)b;

	switch (nr) {
	case ULMK_SYS_EP_CALL:
		assert(a == 7u && scalar_argument(msg) == 4u);
		*msg = scalar_reply(fail == 1 ? ULMK_EINVAL : ULMK_OK, 17u);
		return fail == 2 ? ULMK_ETIMEOUT : ULMK_OK;
	case ULMK_SYS_NOTIF_WAIT:
		assert(a == 2u && b == 1u);
		assert(usart.CR1 == USART_CR1_TXEIE_TXFNFIE ||
		       usart.CR1 == USART_CR1_RXNEIE_RXFNEIE);
		if (!fail) {
			usart.ISR = usart.CR1 == USART_CR1_TXEIE_TXFNFIE ?
				USART_ISR_TXE_TXFNF : USART_ISR_RXNE_RXFNE;
		}
		return ULMK_OK;
	case ULMK_SYS_IRQ_ACK:
		assert(a == 14u && usart.CR1 == 0u);
		return fail == 2 ? ULMK_EINVAL : ULMK_OK;
	case ULMK_SYS_MMAP:
		assert(a == GPIOK_BASE && b == ULMK_BOARD_GPIO_STRIDE);
		assert(a + b <= ULMK_DT_GPIO_BASE + ULMK_DT_GPIO_SIZE);
		assert(c == (ULMK_PERM_READ | ULMK_PERM_WRITE) && d == ULMK_MMAP_PERIPH);
		maps++;
		return (uintptr_t)&port_k;
	case ULMK_SYS_NOTIF_CREATE:
		return 2u;
	case ULMK_SYS_IRQ_BIND_HW:
		assert(a == 14u && b == 2u && c == 0u && d == ULMK_BOARD_NVIC_SRC(18u));
		binds++;
		return fail == 1 ? ULMK_EINVAL : ULMK_OK;
	case ULMK_SYS_NOTIF_DESTROY:
		assert(a == 2u);
		destroys++;
		return ULMK_OK;
	case ULMK_SYS_IRQ_ENABLE:
		return fail == 5 ? ULMK_EINVAL : ULMK_OK;
	case ULMK_SYS_THREAD_SPAWN:
		return fail == 2 ? (uint32_t)ULMK_EPERM : 3u;
	case ULMK_SYS_EP_CALL_TIMEOUT:
		assert(a == 1u && c > 0u);
		msg->words[0] = fail == 3 ? ULMK_ENOMEM : ULMK_OK;
		return fail == 4 ? ULMK_ETIMEOUT : ULMK_OK;
	case ULMK_SYS_THREAD_KILL:
		assert(a == 3u);
		kills++;
		return ULMK_OK;
	case ULMK_SYS_IRQ_DISABLE:
		assert(a == 14u);
		disables++;
		return ULMK_OK;
	default:
		abort();
	}
}

static void startup_retry(void)
{
	ulmk_thread_attr_t attr = {0};
	ulmk_notif_t irq = ULMK_NOTIF_INVALID;

	for (fail = 1; fail <= 5; fail++) {
		assert(start_irq_driver(&attr, 1u, 14u, 18u, &irq) == ULMK_TID_INVALID);
	}
	fail = 0;
	assert(start_irq_driver(&attr, 1u, 14u, 18u, &irq) == 3u);
	assert(binds == 2u && destroys == 1u && disables == 3u && kills == 1u);
}

static void scalar_wire(void)
{
	ulmk_msg_t msg;
	uint32_t value = 99u;
	uint32_t arg;
	uint32_t extra;
	uint16_t pin;

	for (fail = 2; fail >= 0; fail--) {
		msg = scalar_request(1u, 4u);
		assert(scalar_call(7u, &msg, &value) ==
		       (fail == 2 ? ULMK_ETIMEOUT : fail ? ULMK_EINVAL : ULMK_OK));
		assert(value == (fail ? 99u : 17u));
	}
	msg = gpio_request(GPIO_MSG_CONFIG, GPIO_PIN(10u, 7u), 1u, 2u, 0u);
	assert(gpio_unpack(&msg, &pin, &arg, &extra) == ULMK_OK);
	assert(pin == GPIO_PIN(10u, 7u) && arg == 1u && extra == 2u);
	msg.words[0] |= 1u << 16;
	assert(gpio_unpack(&msg, &pin, &arg, &extra) == ULMK_EINVAL);
}

static void fifo_events(void)
{
	struct uart_args a = { .regs = &usart, .irq_notif = 2u, .srpn = 14u };
	uint8_t byte = 0u;

	fail = 1;
	assert(uart_hw_rx(&a, &byte, 0) == ULMK_ETIMEOUT);
	assert(uart_hw_tx(&a, 42u) == ULMK_ETIMEOUT && usart.TDR == 0u);
	fail = 2;
	assert(uart_hw_tx(&a, 42u) == ULMK_EINVAL && usart.TDR == 0u);
	fail = 0;
	assert(uart_hw_tx(&a, 42u) == ULMK_OK && usart.TDR == 42u);
	usart.RDR = 51u;
	assert(uart_hw_rx(&a, &byte, 1) == ULMK_OK && byte == 51u);
}

static void separate_gpio_maps(void)
{
	pinmux_cfg_t cfg = { .port = 10u, .pin = 7u, .dir = PINMUX_DIR_ANALOG };
	pinmux_cfg_t decoded;
	ulmk_msg_t msg = {0};
	int level;

	pinmux_pack(&msg, &cfg);
	assert(pinmux_unpack(&msg, &decoded) == ULMK_OK);
	assert(pinmux_apply(&decoded) == ULMK_OK);
	assert(port_k.MODER == (LL_GPIO_MODE_ANALOG << 14) && maps == 1u);
	cfg.alt = 14u;
	pinmux_pack(&msg, &cfg);
	assert(pinmux_unpack(&msg, &decoded) == ULMK_EINVAL);
	cfg.dir = PINMUX_DIR_OUT;
	assert(pinmux_apply(&cfg) == ULMK_OK && maps == 1u);
	assert(port_k.AFR[0] == (14u << 28));
	assert(gpio_write_level(GPIO_PIN(10u, 16u), 1) == ULMK_EINVAL);
	assert(gpio_read_level(GPIO_PIN(11u, 1u), &level) == ULMK_EINVAL);
	assert(gpio_write_level(GPIO_PIN(10u, 6u), 1) == ULMK_OK);
	assert(port_k.BSRR == (1u << 6) && maps == 2u);
	port_k.IDR = 1u << 6;
	assert(gpio_read_level(GPIO_PIN(10u, 6u), &level) == ULMK_OK);
	assert(level == 1 && maps == 2u);
}

static void can_wire(void)
{
	ulmk_msg_t msg = { .words = { 0x7ffu, 8u, 0x03020100u, 0x07060504u } };
	can_frame_t frame;

	assert(can_unpack_send(&msg, &frame) == ULMK_OK);
	assert(frame.data[0] == 0u && frame.data[7] == 7u);
	can_pack_recv(&msg, &frame);
	assert(msg.words[1] == 0x807ffu && msg.words[3] == 0x07060504u);
	assert(can_unpack_recv(&msg, &frame) == ULMK_OK);
	assert(can_pack_send(&msg, &frame) == ULMK_OK);
	assert(msg.words[0] == 0x7ffu && msg.words[1] == 8u);
	msg.words[1] = 9u << 16;
	assert(can_unpack_recv(&msg, &frame) == ULMK_EINVAL);
	msg.words[1] = 9u;
	assert(can_unpack_send(&msg, &frame) == ULMK_EINVAL);
}

int main(void)
{
	startup_retry();
	scalar_wire();
	fifo_events();
	separate_gpio_maps();
	can_wire();
	puts("Linum startup, scalar IPC, UART IRQ, GPIOK, pinmux and CAN: PASS");
	return 0;
}
