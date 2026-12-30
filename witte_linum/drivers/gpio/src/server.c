/* SPDX-License-Identifier: MIT */
#include <gpio/_hardware.h>
#include <gpio/_protocol.h>
#include <ulmk/driver.h>
#include "gpio_internal.h"

#define GPIO_STACK_SIZE		1536u

ulmk_ep_t g_gpio_eps[GPIO_MAX] __attribute__((section(".user_bss")));
static struct gpio_server_args g_gpio[GPIO_MAX] __attribute__((section(".user_bss")));
static ulmk_tid_t servers[GPIO_MAX] __attribute__((section(".user_bss")));

ulmk_tid_t gpio_init(uint8_t n)
{
	ulmk_thread_attr_t attr = {
		.name = "gpio", .entry = gpio_server, .priority = 1u,
		.stack_size = GPIO_STACK_SIZE, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_PERIPH, .resource_mask = ULMK_BOARD_RESOURCE(GPIO),
	};
	struct gpio_server_args *args;
	ulmk_tid_t tid;

	if (n >= GPIO_MAX || g_gpio_eps[n] != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	args = &g_gpio[n];
	args->ep = ulmk_ep_create();
	if (args->ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	/* No EXTI route: the class only waits on the endpoint. */
	args->index = n;
	attr.arg = args;
	tid = ulmk_thread_create(&attr);
	if (tid != ULMK_TID_INVALID && tid != (ulmk_tid_t)ULMK_EPERM) {
		if (gpio_ready(args->ep) == ULMK_OK) {
			servers[n] = tid;
			g_gpio_eps[n] = args->ep;
			return tid;
		}
		(void)ulmk_thread_kill(tid);
	}
	(void)ulmk_ep_destroy(args->ep);
	return ULMK_TID_INVALID;
}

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
