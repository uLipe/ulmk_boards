/* SPDX-License-Identifier: MIT */
#ifndef UL_TEST_STARTUP_H
#define UL_TEST_STARTUP_H

#include <pinmux.h>

static bool pads_ready;
static uint8_t expected_irq;
static uintptr_t expected_src;
static uint64_t expected_resources;
static ulmk_tid_t spawn_result;
static int bind_result;
static int init_result;
static unsigned int binds;
static unsigned int kills;
static unsigned int destroyed;

bool pinmux_started(uint8_t n)
{
	assert(n == 0u);
	return pads_ready;
}

static int bind_hw(uint8_t irq, ulmk_notif_t notif, uint32_t bit, uintptr_t src)
{
	assert(irq == expected_irq && src == expected_src);
	assert(notif == 3u && bit == 0u);
	binds++;
	return bind_result;
}

static ulmk_tid_t spawn(const ulmk_thread_attr_t *attr)
{
	assert(attr->entry && attr->arg && attr->privilege == ULMK_PRIV_DRIVER);
	assert(attr->resource_mask == expected_resources);
	return spawn_result;
}

int test_call(ulmk_ep_t ep, ulmk_msg_t *msg)
{
	assert(ep == 2u && msg->label == 0u);
	msg->words[0] = (uint32_t)init_result;
	return ULMK_OK;
}

#define ulmk_ep_create() 2u
#define ulmk_ep_destroy(ep) (assert((ep) == 2u), destroyed++)
#define ulmk_notif_create() 3u
#define ulmk_notif_destroy(n) assert((n) == 3u)
#define ulmk_irq_bind_hw bind_hw
#define ulmk_irq_disable(irq) assert((irq) == expected_irq)
#define ulmk_thread_create spawn
#define ulmk_thread_kill(tid) (assert((tid) == spawn_result), kills++)

static void check_startup(ulmk_tid_t (*init)(void), ulmk_ep_t *published)
{
	assert(init() == ULMK_TID_INVALID && binds == 0);
	pads_ready = true;
	bind_result = ULMK_ENOSPC;
	assert(init() == ULMK_TID_INVALID && binds == 1 && destroyed == 1);
	bind_result = ULMK_OK;
	spawn_result = ULMK_TID_INVALID;
	assert(init() == ULMK_TID_INVALID && binds == 2 && destroyed == 2);
	spawn_result = (ulmk_tid_t)ULMK_EPERM;
	assert(init() == ULMK_TID_INVALID && binds == 2 && destroyed == 3);
	spawn_result = 0x70000800u;
	init_result = ULMK_EPERM;
	assert(init() == ULMK_TID_INVALID && kills == 1 && destroyed == 4);
	assert(*published == ULMK_EP_INVALID);
	init_result = ULMK_OK;
	assert(init() == spawn_result && binds == 2 && *published == 2u);
	assert(init() == ULMK_TID_INVALID && *published == 2u);
}

#endif
