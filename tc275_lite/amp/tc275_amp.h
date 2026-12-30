/* SPDX-License-Identifier: MIT */
#ifndef UL_TC275_AMP_H
#define UL_TC275_AMP_H

#include <stdbool.h>
#include <stdint.h>
#include <amp/remote.h>
#include <amp_topology.h>
#include <ulmk/config.h>
#include <ulmk/microkernel.h>
#include <ulmk/resources.h>
#include <ulmk_assymetric.h>

/* Root starts the GPSR server with the worker as its only client.
 * The entry receives an events handle; worker_open waits for the server.
 */
int tc275_amp_start_worker(void (*entry)(void *), uint64_t resources);
int tc275_amp_worker_open(ulmk_notif_t events, void **ring);
int tc275_amp_open(ulmk_notif_t events, void **ring);
int tc275_amp_kick(void);
/* A zero timeout waits indefinitely for the next doorbell. */
int tc275_amp_wait(ulmk_notif_t events, uint32_t timeout_ms);
int tc275_amp_close(void);

/* On cold boot either kernel can arm RX first. Reserve the final cache line. */
#define TC275_AMP_LINK_BYTES	(AMP_PEER_0_SHARED_SIZE - AMP_ALIGNMENT)
#ifdef ULMK_TRICORE_BOOT_CPU
int tc275_amp_listen(void *ring);
int tc275_amp_dispatch(struct amp_remote *remote, void *ring, ulmk_notif_t events);
#else
int tc275_amp_wait_remote(void *ring, ulmk_notif_t events, uint32_t timeout_ms);
#endif

/* STM2 is a separate mapping; only the host may own its compare interrupt. */
int tc275_amp_clock_open(bool pace);
uint32_t tc275_amp_ticks(void);
#ifndef ULMK_TRICORE_BOOT_CPU
uint32_t tc275_amp_now_ms(void);
int tc275_amp_pace_start(ulmk_notif_t events);
int tc275_amp_pace_wait(ulmk_notif_t events, uint32_t target);
int tc275_amp_pace_stop(void);
#endif

#endif
