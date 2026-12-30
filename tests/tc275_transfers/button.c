/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <gpio.h>
#include <input/_hardware.h>
#include <input/_protocol.h>

static struct input_source *source;
static ulmk_ep_t ep;
static ulmk_tid_t tid;
static int level;
static int config_status;
static unsigned int kills;
static unsigned int destroys;

int gpio_config(uint8_t n, uint16_t pin, uint32_t dir, uint32_t pull)
{
	assert(!n && pin == GPIO_PIN(0u, 7u));
	assert(dir == GPIO_DIR_IN && pull == GPIO_PULL_UP);
	return config_status;
}

int gpio_get(uint8_t n, uint16_t pin, int *value)
{
	assert(!n && pin == GPIO_PIN(0u, 7u));
	if (level < 0) {
		return level;
	}
	*value = level;
	return ULMK_OK;
}

void input_server(void *arg)
{
	(void)arg;
	assert(false);
}

static ulmk_tid_t spawn(const ulmk_thread_attr_t *attr)
{
	assert(attr->entry == input_server && attr->caps == ULMK_CAP_NONE);
	assert(!attr->resource_mask);
	source = attr->arg;
	assert(source->ep == ep && !source->wait && !source->pointer);
	return tid;
}

static int ready(ulmk_ep_t target, ulmk_msg_t *msg, uint32_t timeout_ms)
{
	assert(target == ep && timeout_ms && msg->label == INPUT_MSG_READY);
	input_pack_status(msg, source->init(source->ctx));
	return ULMK_OK;
}

#define ulmk_ep_create() ep
#define ulmk_thread_create(attr) spawn(attr)
#define ulmk_ep_call_timeout ready
#define ulmk_thread_kill(id) (assert((id) == tid), kills++, ULMK_OK)
#define ulmk_ep_destroy(id) (assert((id) == ep), destroys++, ULMK_OK)
#include <drivers/button/src/hardware.c>

int main(void)
{
	struct ulmk_device_desc desc = { 0 };
	struct ulmk_device_binding out = { 0 };

	assert(ulmk_start_button(&desc, NULL, &out) == ULMK_ENOMEM);
	ep = 4u;
	assert(ulmk_start_button(&desc, NULL, &out) == ULMK_ENOMEM);
	assert(destroys == 1u && !kills);
	tid = 7u;
	config_status = ULMK_EPERM;
	assert(ulmk_start_button(&desc, NULL, &out) == ULMK_EPERM);
	assert(destroys == 2u && kills == 1u && !out.server && !out.ep);
	config_status = ULMK_OK;
	assert(ulmk_start_button(&desc, NULL, &out) == ULMK_OK);
	assert(out.server == tid && out.ep == ep && source->key_code == ULMK_INPUT_KEY_ENTER);
	assert(source->key(source->ctx) == 1);
	level = 1;
	assert(source->key(source->ctx) == 0);
	level = ULMK_ESRCH;
	assert(source->key(source->ctx) == ULMK_ESRCH);
	assert(ulmk_start_button(&desc, NULL, &out) == ULMK_EINVAL);
	puts("TC275 GPIO -> INPUT: PASS");
	return 0;
}
