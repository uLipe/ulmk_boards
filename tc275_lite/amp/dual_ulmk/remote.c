/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <ulmk/config.h>
#include <ulmk/platform.h>
#include <ulmk_assymetric.h>
#include <gpsr.h>
#include "_dual.h"

#define MAP_RW		(ULMK_PERM_READ | ULMK_PERM_WRITE)
#define TIM0		(*(const volatile uint32_t *)ULMK_DT_AMP_TIME_BASE)
#define START_BRIDGE	(1u << 1)

_Static_assert(ULMK_TRICORE_BOOT_CPU == 2 && ULMK_ARCH_NUM_CPU == 1 &&
	       !ULMK_CONFIG_ENABLE_SMP && !ULMK_CONFIG_IRQ_ATTACH &&
	       ULMK_CONFIG_TICK_HZ == 1000, "CPU2 UP only");
_Static_assert(ULMK_BOARD_REMOTE_TICK_BASE == 0xf0000100u &&
	       ULMK_BOARD_REMOTE_TICK_SRC == 0xf0038498u &&
	       ULMK_BOARD_IRQ_TICK != AMP_PEER_0_IRQ, "reserve STM1 for tick");
_Static_assert(ULMK_DT_KERNEL_FLASH_BASE == AMP_PEER_0_CODE_REMOTE_BASE &&
	       ULMK_DT_KERNEL_FLASH_SIZE == AMP_PEER_0_CODE_SIZE &&
	       ULMK_DT_KERNEL_RAM_BASE == AMP_PEER_0_DATA_REMOTE_BASE &&
	       ULMK_DT_KERNEL_RAM_SIZE == AMP_PEER_0_DATA_SIZE &&
	       ULMK_DT_SHARED_RAM_BASE == AMP_PEER_0_SHARED_REMOTE_BASE &&
	       ULMK_DT_SHARED_RAM_SIZE == AMP_PEER_0_SHARED_SIZE &&
	       ULMK_DT_AMP_TIME_BASE == 0xf0000210u &&
	       ULMK_DT_AMP_TIME_SIZE == 8u && ULMK_RESOURCE_MASK == 3u,
	       "remote inventory must expose only shared DSPR2 and STM2 slice");
_Static_assert(ULMK_MSG_WORDS == AMP_WORDS, "incompatible IPC payload");

static ulmk_ep_t service_ep;

static void echo_service(void *arg)
{
	ulmk_tid_t sender;
	ulmk_msg_t msg;
	uint32_t calls = 0;

	(void)arg;
	while (ulmk_ep_recv(service_ep, &msg, &sender) == ULMK_OK) {
		msg.label = ++calls;
		if (ulmk_ep_reply(sender, &msg) != ULMK_OK) {
			break;
		}
	}
	ulmk_thread_exit();
}

static int local_echo(struct amp_message *frame)
{
	ulmk_msg_t msg;
	uint32_t i;

	if (frame->type != AMP_REQUEST || frame->service || frame->op >= 32 ||
	    frame->count != AMP_WORDS || frame->status) {
		return AMP_PROTOCOL;
	}
	msg.label = frame->op;
	for (i = 0; i < AMP_WORDS; i++) {
		msg.words[i] = frame->words[i];
	}
	if (ulmk_ep_call_timeout(service_ep, &msg, 500) != ULMK_OK ||
	    msg.label != DUAL_PROGRESS->calls + 1u) {
		return AMP_IO;
	}
	DUAL_PROGRESS->calls = msg.label;
	for (i = 0; i < AMP_WORDS; i++) {
		frame->words[i] = msg.words[i];
	}
	frame->type = AMP_REPLY;
	return AMP_OK;
}

static int exchange(struct amp_link *link, void *ring)
{
	bool first = !link->base;
	struct amp_message msg;
	int rc;

	if (first) {
		rc = amp_link_join(link, ring, DUAL_QUEUE_BYTES, NULL);
		if (rc != AMP_OK || link->depth != 4) {
			return AMP_PROTOCOL;
		}
	}
	rc = amp_recv(link, &msg);
	if (rc != AMP_OK) {
		return rc;
	}
	if (first) {
		if (msg.type != AMP_HELLO || msg.slot || msg.seq || msg.service ||
		    msg.op || msg.count || msg.status) {
			return AMP_PROTOCOL;
		}
		msg.type = AMP_OFFER;
		msg.op = 1;
		msg.count = 1;
		msg.words[0] = UINT32_MAX;
		rc = amp_send(link, &msg);
		msg.type = AMP_READY;
		msg.op = 0;
		msg.count = 0;
	} else {
		rc = local_echo(&msg);
	}
	return rc == AMP_OK ? amp_send(link, &msg) : rc;
}

static int signal_host(void)
{
	__asm__ volatile("dsync" ::: "memory");
	return gpsr_kick(GPSR_CPU0_CPU2) == ULMK_OK ? AMP_OK : AMP_IO;
}

static int start_irq(ulmk_notif_t events)
{
	uint32_t start;
	uint32_t i;

	if (!ulmk_mem_map_resource(ULMK_RESOURCE_ID_AMP_TIME, ULMK_PERM_READ) ||
	    gpsr_open(GPSR_CPU0_CPU2, events) != ULMK_OK) {
		return AMP_IO;
	}
	DUAL_PROGRESS->stage = 2;
	start = TIM0;
	/*
	 * Host root delays 1.5 s for serial capture. Require two tick-driven
	 * wakes and a bound GPSR01 before sending the only boot notification.
	 */
	for (i = 1; i <= 2; i++) {
		if (ulmk_sleep_ms(1000) != ULMK_OK) {
			return AMP_IO;
		}
		DUAL_PROGRESS->sleeps = i;
	}
	DUAL_PROGRESS->elapsed = TIM0 - start;
	if (DUAL_HOST_ARMED != 1) {
		return AMP_OFFLINE;
	}
	DUAL_PROGRESS->stage = DUAL_READY;
	return signal_host();
}

static void bridge(void *arg)
{
	struct amp_link link = { 0 };
	ulmk_notif_t events = (ulmk_notif_t)arg;
	uint32_t bits;
	void *ring;
	int rc;

	if (ulmk_notif_wait(events, START_BRIDGE, &bits) != ULMK_OK ||
	    bits != START_BRIDGE) {
		ulmk_thread_exit();
	}
	ring = ulmk_mem_map_resource(ULMK_RESOURCE_ID_SHARED_RAM, MAP_RW);
	if (!ring || ulmk_cpu_id() != 0) {
		ulmk_thread_exit();
	}
	DUAL_PROGRESS->stage = 1;
	rc = start_irq(events);
	while (rc == AMP_OK) {
		if (ulmk_notif_wait(events, GPSR_RX, &bits) != ULMK_OK || bits != GPSR_RX) {
			rc = AMP_IO;
			break;
		}
		__asm__ volatile("dsync" ::: "memory");
		rc = exchange(&link, ring);
		if (rc == AMP_OK) {
			rc = signal_host();
		}
	}
	DUAL_PROGRESS->stage = (uint32_t)rc;
	__asm__ volatile("dsync" ::: "memory");
	ulmk_thread_exit();
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	const ulmk_thread_attr_t service = {
		.name = "echo", .entry = echo_service, .priority = 3u,
		.stack_size = 2048u, .privilege = ULMK_PRIV_USER, .caps = ULMK_CAP_NONE
	};
	ulmk_thread_attr_t driver = {
		.name = "amp2", .entry = bridge, .priority = 2u, .stack_size = 4096u,
		.privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_MAP_SHARED | ULMK_CAP_MAP_PERIPH,
		.resource_mask = ULMK_RESOURCE_MASK
	};
	ulmk_notif_t events;
	ulmk_tid_t client;

	if (info->resource_mask != ULMK_RESOURCE_MASK || ulmk_cpu_id() != 0) {
		ulmk_thread_exit();
	}
	ulmk_tick_start();
	service_ep = ulmk_ep_create();
	events = ulmk_notif_create();
	if (service_ep == ULMK_EP_INVALID || events == ULMK_NOTIF_INVALID ||
	    ulmk_thread_create(&service) == ULMK_TID_INVALID) {
		ulmk_thread_exit();
	}
	driver.arg = (void *)events;
	client = ulmk_thread_create(&driver);
	if (client == ULMK_TID_INVALID ||
	    gpsr_init(GPSR_CPU0_CPU2, client) == ULMK_TID_INVALID ||
	    ulmk_notif_signal(events, START_BRIDGE) != ULMK_OK) {
		ulmk_thread_exit();
	}
	ulmk_thread_exit();
}
