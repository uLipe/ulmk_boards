/* SPDX-License-Identifier: MIT */
#include <ulmk/driver.h>
#include <gpio.h>
#include <input/_hardware.h>
#include <input/_protocol.h>
#include "board_config.h"

#define BUTTON_PIN	GPIO_PIN(ULMK_BOARD_BUTTON_PORT, ULMK_BOARD_BUTTON_PIN)

/* P00.7 has no ERU route. Only the GPIO service owns the port. */
static int configure(void *ctx)
{
	(void)ctx;
	return gpio_config(0u, BUTTON_PIN, GPIO_DIR_IN, GPIO_PULL_UP);
}

static int sample(void *ctx)
{
	int level;
	int rc;

	(void)ctx;
	rc = gpio_get(0u, BUTTON_PIN, &level);
	return rc == ULMK_OK ? !level : rc;
}

static struct input_source button __attribute__((section(".user_bss")));

int ulmk_start_button(const struct ulmk_device_desc *desc,
		      const ulmk_boot_info_t *info, struct ulmk_device_binding *out)
{
	ulmk_thread_attr_t attr = {
		.name = "button", .entry = input_server, .arg = &button,
		.priority = 3u, .stack_size = 1536u,
		.privilege = ULMK_PRIV_DRIVER, .caps = ULMK_CAP_NONE,
	};
	ulmk_msg_t msg = input_request(INPUT_MSG_READY, 0u);
	ulmk_tid_t tid;
	int rc;
	int cleanup;

	(void)info;
	if (desc->instance || button.ep != ULMK_EP_INVALID) {
		return ULMK_EINVAL;
	}
	button = (struct input_source){
		.ep = ulmk_ep_create(), .init = configure, .key = sample,
		.key_code = ULMK_INPUT_KEY_ENTER,
	};
	if (button.ep == ULMK_EP_INVALID) {
		return ULMK_ENOMEM;
	}
	tid = ulmk_thread_create(&attr);
	if (tid == ULMK_TID_INVALID || (int32_t)tid == ULMK_EPERM) {
		rc = tid == ULMK_TID_INVALID ? ULMK_ENOMEM : ULMK_EPERM;
	} else {
		rc = ulmk_ep_call_timeout(button.ep, &msg, 100u);
		if (rc == ULMK_OK) {
			rc = input_status(&msg);
		}
		if (rc == ULMK_OK) {
			out->ep = button.ep;
			out->server = tid;
			return ULMK_OK;
		}
		cleanup = ulmk_thread_kill(tid);
		if (cleanup != ULMK_OK && cleanup != ULMK_ESRCH) {
			return cleanup;
		}
	}
	cleanup = ulmk_ep_destroy(button.ep);
	if (cleanup != ULMK_OK) {
		return cleanup;
	}
	button.ep = ULMK_EP_INVALID;
	return rc;
}
