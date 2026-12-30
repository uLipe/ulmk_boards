/* SPDX-License-Identifier: MIT */
#include <gpsr.h>
#include <ulmk/platform.h>
#include "tc275_amp.h"

#ifdef ULMK_TRICORE_BOOT_CPU
#define RING_ID	ULMK_RESOURCE_ID_SHARED_RAM
_Static_assert(ULMK_TRICORE_BOOT_CPU == AMP_PEER_0_CPU && ULMK_ARCH_NUM_CPU == 1 &&
	       !ULMK_CONFIG_ENABLE_SMP && !ULMK_CONFIG_IRQ_ATTACH, "remote must run UP");
_Static_assert(ULMK_DT_KERNEL_FLASH_BASE == AMP_PEER_0_CODE_REMOTE_BASE &&
	       ULMK_DT_KERNEL_FLASH_SIZE == AMP_PEER_0_CODE_SIZE &&
	       ULMK_DT_KERNEL_RAM_BASE == AMP_PEER_0_DATA_REMOTE_BASE &&
	       ULMK_DT_KERNEL_RAM_SIZE == AMP_PEER_0_DATA_SIZE &&
	       ULMK_DT_SHARED_RAM_BASE == AMP_PEER_0_SHARED_REMOTE_BASE &&
	       ULMK_DT_SHARED_RAM_SIZE == AMP_PEER_0_SHARED_SIZE, "remote window mismatch");
_Static_assert(ULMK_BOARD_REMOTE_TICK_BASE == 0xf0000100u &&
	       ULMK_BOARD_REMOTE_TICK_SRC == 0xf0038498u &&
	       ULMK_BOARD_IRQ_TICK != AMP_PEER_0_IRQ, "reserve STM1 for tick");
#else
#define RING_ID	ULMK_RESOURCE_ID_AMP_RING
#endif

#define GPSR_STARTED	(1u << 2)

int tc275_amp_start_worker(void (*entry)(void *), uint64_t resources)
{
	ulmk_thread_attr_t attr = {
		.name = "amp", .entry = entry, .priority = 2u, .stack_size = 4096u,
		.privilege = ULMK_PRIV_DRIVER, .resource_mask = resources,
		.caps = ULMK_CAP_MAP_SHARED
	};
	const uint64_t clock = UINT64_C(1) << ULMK_RESOURCE_ID_AMP_TIME;
	const uint64_t ring = UINT64_C(1) << RING_ID;
	ulmk_notif_t events;
	ulmk_tid_t tid;

	if (!entry || !(resources & ring) || (resources & ~(ring | clock))) {
		return AMP_INVALID;
	}
	if (resources & clock) {
		attr.caps |= ULMK_CAP_MAP_PERIPH;
	}
	events = ulmk_notif_create();
	if (events == ULMK_NOTIF_INVALID) {
		return AMP_IO;
	}
	attr.arg = (void *)events;
	tid = ulmk_thread_create(&attr);
	if (tid == ULMK_TID_INVALID || (int32_t)tid == ULMK_EPERM ||
	    gpsr_init(GPSR_CPU0_CPU2, tid) == ULMK_TID_INVALID ||
	    ulmk_notif_signal(events, GPSR_STARTED) != ULMK_OK) {
		/* Destroy also releases an already blocked worker with an error. */
		return ulmk_notif_destroy(events) == ULMK_OK ? AMP_IO : AMP_DENIED;
	}
	return AMP_OK;
}

int tc275_amp_worker_open(ulmk_notif_t events, void **ring)
{
	uint32_t bits;

	if (ulmk_notif_wait(events, GPSR_STARTED, &bits) != ULMK_OK || bits != GPSR_STARTED) {
		return AMP_IO;
	}
	return tc275_amp_open(events, ring);
}

int tc275_amp_open(ulmk_notif_t events, void **ring)
{
	void *base;

	if (!ring || events == ULMK_NOTIF_INVALID) {
		return AMP_INVALID;
	}
	base = ulmk_mem_map_resource(RING_ID, ULMK_PERM_READ | ULMK_PERM_WRITE);
	if (!base) {
		return AMP_DENIED;
	}
	if (gpsr_open(GPSR_CPU0_CPU2, events) != ULMK_OK) {
		return AMP_IO;
	}
	*ring = base;
	return AMP_OK;
}

int tc275_amp_kick(void)
{
	__asm__ volatile("dsync" ::: "memory");
	return gpsr_kick(GPSR_CPU0_CPU2) == ULMK_OK ? AMP_OK : AMP_IO;
}

int tc275_amp_wait(ulmk_notif_t events, uint32_t timeout_ms)
{
	uint32_t bits;
	int rc;

	if (timeout_ms) {
		rc = ulmk_notif_wait_timeout(events, GPSR_RX, &bits, timeout_ms);
	} else {
		rc = ulmk_notif_wait(events, GPSR_RX, &bits);
	}
	if (rc != ULMK_OK || bits != GPSR_RX) {
		return rc == ULMK_ETIMEOUT ? AMP_TIMEOUT : AMP_IO;
	}
	__asm__ volatile("dsync" ::: "memory");
	return AMP_OK;
}

int tc275_amp_close(void)
{
	return gpsr_close(GPSR_CPU0_CPU2) == ULMK_OK ? AMP_OK : AMP_IO;
}

/* The loader zeros this line before release. Only the remote publishes it. */
static volatile uint32_t *rx_armed(void *ring)
{
	return (volatile uint32_t *)((uint8_t *)ring + TC275_AMP_LINK_BYTES);
}

#ifdef ULMK_TRICORE_BOOT_CPU
int tc275_amp_listen(void *ring)
{
	*rx_armed(ring) = 1u;
	return tc275_amp_kick();
}

int tc275_amp_dispatch(struct amp_remote *remote, void *ring, ulmk_notif_t events)
{
	uint16_t tx;
	int rc;

	rc = tc275_amp_wait(events, 0u);
	if (rc != AMP_OK) {
		return rc;
	}
	rc = amp_remote_attach(remote, ring, TC275_AMP_LINK_BYTES, NULL);
	while (rc == AMP_OK) {
		/* Coalesce the batch, including OFFER + READY, into one GPSR. */
		tx = remote->link.tx;
		do {
			rc = amp_remote_process(remote);
		} while (rc == AMP_OK);
		if (rc == AMP_OFFLINE) {
			/* STOPPED has been published and the runtime detached. */
			return tc275_amp_kick() == AMP_OK ? AMP_OFFLINE : AMP_IO;
		}
		if (rc != AMP_EMPTY && rc != AMP_BUSY) {
			return rc;
		}
		if (remote->link.tx != tx && tc275_amp_kick() != AMP_OK) {
			return AMP_IO;
		}
		rc = tc275_amp_wait(events, 0u);
	}
	return rc;
}
#else
int tc275_amp_wait_remote(void *ring, ulmk_notif_t events, uint32_t timeout_ms)
{
	int rc;

	/* A kick before host bind may be lost; the published state survives it. */
	if (!*rx_armed(ring)) {
		rc = tc275_amp_wait(events, timeout_ms);
		if (rc != AMP_OK) {
			return rc;
		}
	}
	__asm__ volatile("dsync" ::: "memory");
	return *rx_armed(ring) == 1u ? AMP_OK : AMP_PROTOCOL;
}
#endif
