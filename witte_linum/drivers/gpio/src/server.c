/* SPDX-License-Identifier: MIT */
/*
 * Pinmux owns pad configuration; digital I/O uses the GPIO server's own maps.
 * EXTI subscribe is not implemented yet (ENOTSUP).
 */
#include <ulmk/microkernel.h>
#include <stdint.h>
#ifdef ULMK_USERSPACE_DRIVERS
#include <ulmk/driver.h>
#define GPIO_MSG_EDGES		5u
#endif
#include "gpio_internal.h"
#include "board_config.h"
#include <pinmux.h>
#include "_hardware.h"
#include "../../common/_scalar.h"

#define GPIO_STACK_SIZE		1536u

ulmk_ep_t g_gpio_eps[GPIO_MAX];
#ifdef ULMK_USERSPACE_DRIVERS
static ulmk_tid_t servers[GPIO_MAX] __attribute__((section(".user_bss")));
#endif

static int do_config(uint16_t enc, uint32_t dir, uint32_t pull)
{
	pinmux_cfg_t cfg;

	if (dir > GPIO_DIR_OUT || pull > GPIO_PULL_DOWN) {
		return ULMK_EINVAL;
	}
	cfg.port  = (uint8_t)(enc >> 8);
	cfg.pin   = (uint8_t)(enc & 0xFFu);
	cfg.dir   = (dir == GPIO_DIR_IN) ? PINMUX_DIR_IN : PINMUX_DIR_OUT;
	cfg.pull  = (uint8_t)pull;
	cfg.alt   = PINMUX_ALT_GPIO;
	cfg.flags = 0u;
	return pinmux_config(0u, &cfg);
}

static int dispatch(const ulmk_msg_t *msg, int *level)
{
	uint16_t pin;
	uint32_t arg;
	uint32_t extra;

	if (gpio_unpack(msg, &pin, &arg, &extra) != ULMK_OK) {
		return ULMK_EINVAL;
	}
	switch (msg->label) {
	case GPIO_MSG_CONFIG:
		return do_config(pin, arg, extra);
	case GPIO_MSG_SET:
		return gpio_write_level(pin, (int)arg);
	case GPIO_MSG_GET:
		return gpio_read_level(pin, level);
#ifdef ULMK_USERSPACE_DRIVERS
	case GPIO_MSG_EDGES:
		*level = GPIO_EVT_NONE;
		return ULMK_OK;
#endif
	case GPIO_MSG_SUBSCRIBE:
		return ULMK_ENOTSUP;
	default:
		return ULMK_EINVAL;
	}
}

static void gpio_server(void *arg)
{
	ulmk_msg_t msg;
	ulmk_ep_t ep = (ulmk_ep_t)(uintptr_t)arg;
	ulmk_msg_t reply;
	ulmk_tid_t sender;
	int level;
	int rc;

	for (;;) {
		if (ulmk_ep_recv(ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		level = 0;
		rc = dispatch(&msg, &level);
		reply = scalar_reply(rc, level);
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

ulmk_tid_t gpio_init(uint8_t n)
{
	ulmk_thread_attr_t attr = {0};
	ulmk_ep_t ep;
	ulmk_tid_t tid;

	if (n >= GPIO_MAX || g_gpio_eps[n] != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}

	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}

	attr.name       = "gpio";
	attr.entry      = gpio_server;
	attr.arg        = (void *)(uintptr_t)ep;
	attr.priority   = 1u;
	attr.stack_size = GPIO_STACK_SIZE;
	attr.privilege  = ULMK_PRIV_DRIVER;
	attr.caps = ULMK_CAP_MAP_PERIPH;
	attr.resource_mask = ULMK_BOARD_RESOURCE(GPIO);

	tid = ulmk_thread_create(&attr);
	if (tid == ULMK_TID_INVALID || (int32_t)tid == ULMK_EPERM) {
		ulmk_ep_destroy(ep);
		return ULMK_TID_INVALID;
	}
#ifdef ULMK_USERSPACE_DRIVERS
	servers[n] = tid;
#endif
	g_gpio_eps[n] = ep;
	return tid;
}

#ifdef ULMK_USERSPACE_DRIVERS
int ulmk_start_gpio(const struct ulmk_device_desc *desc, const ulmk_boot_info_t *info,
		    struct ulmk_device_binding *out)
{
	uint8_t n = desc->instance;

	(void)info;
	if (n >= GPIO_MAX) {
		return ULMK_EINVAL;
	}
	if (g_gpio_eps[n] == ULMK_EP_INVALID) {
		return ULMK_ESRCH;
	}
	out->ep = g_gpio_eps[n];
	out->server = servers[n];
	return ULMK_OK;
}
#endif
