/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <amp_rpc.h>
#include <ulmk/microkernel.h>
#include <board_console.h>
#include <gpsr.h>
#include "_gate.h"

#define MAP_RW		(ULMK_PERM_READ | ULMK_PERM_WRITE)
#ifdef GATE_DUAL
#define TIME_PERMS	ULMK_PERM_READ
#define GATE_CAPS	(ULMK_CAP_MAP_PERIPH | ULMK_CAP_MAP_SHARED)
#else
#define TIME_PERMS	MAP_RW
#define GATE_CAPS	(ULMK_CAP_MAP_PERIPH | ULMK_CAP_MAP_SHARED | ULMK_CAP_IRQ)
#endif
#define ROUNDS		128u
#define RANK_INDEX(n, p)	(((p) * (n) - 1u) / 100u)
#define IPC_CPU		(AMP_HOST_CPU_COUNT - 1u)

static ulmk_ep_t gate_ep;
static ulmk_tid_t owner;

#ifdef GATE_DUAL
#define HOST_MODE	"DUAL-UP"
#define IPC_PATH	"ipc_cpu0_cpu0"
#elif ULMK_CONFIG_ENABLE_SMP
#define HOST_MODE	"SMP2"
#define IPC_PATH	"ipc_cpu0_cpu1"
#else
#define HOST_MODE	"UP"
#define IPC_PATH	"ipc_cpu0_cpu0"
#endif

static ulmk_ep_t witness_ep;

/* Only the untimed calls bracketing the workload include a CPU ID syscall. */
static void witness(void *arg)
{
	ulmk_tid_t sender;
	ulmk_msg_t msg;
	uint32_t i;

	(void)arg;
	for (i = 1; i <= ROUNDS + 2; i++) {
		if (ulmk_ep_recv(witness_ep, &msg, &sender) != ULMK_OK) {
			break;
		}
		if (i == 1 || i == ROUNDS + 2) {
			msg.label = i;
			msg.words[0] = ulmk_cpu_id();
		}
		if (ulmk_ep_reply(sender, &msg) != ULMK_OK) {
			break;
		}
	}
	ulmk_thread_exit();
}

static bool start_witness(void)
{
	ulmk_thread_attr_t attr = {
		.name = "witness", .entry = witness, .priority = 3u, .stack_size = 1536u,
		.privilege = ULMK_PRIV_USER, .caps = ULMK_CAP_NONE, .cpu = IPC_CPU
	};

	witness_ep = ulmk_ep_create();
	return witness_ep != ULMK_EP_INVALID &&
	       ulmk_thread_create(&attr) != ULMK_TID_INVALID;
}

static bool check_witness(uint32_t expected)
{
	ulmk_msg_t msg = { 0 };

	return ulmk_cpu_id() == 0 &&
	       ulmk_ep_call_timeout(witness_ep, &msg, 1000) == ULMK_OK &&
	       msg.label == expected && msg.words[0] == IPC_CPU;
}

static int kick_wait(ulmk_notif_t events)
{
	uint32_t bits;
	int rc;

	__asm__ volatile("dsync" ::: "memory");
	rc = gpsr_kick(GPSR_CPU0_CPU2);
	if (rc == ULMK_OK) {
		rc = ulmk_notif_wait_timeout(events, GPSR_RX, &bits, 1000u);
	}
	if (rc != ULMK_OK || bits != GPSR_RX) {
		board_console_printf("GPSR: wait=%d stage=%x\n", rc, GATE_TRACE);
		return rc == ULMK_ETIMEOUT ? AMP_TIMEOUT : AMP_IO;
	}
	__asm__ volatile("dsync" ::: "memory");
	return AMP_OK;
}

#ifndef GATE_DUAL
/* No queue, AMP frame, stream or compare interrupt in this exchange. */
static int mailbox_gate(ulmk_notif_t events)
{
	uint32_t i;
	int rc;

	for (i = 1; i <= GATE_PULSES; i++) {
		rc = kick_wait(events);
		if (rc != AMP_OK || GATE_PROBE != i || GATE_TRACE != 1u) {
			board_console_printf("GPSR: pulse=%u received=%u\n", i, GATE_PROBE);
			return rc == AMP_OK ? AMP_PROTOCOL : rc;
		}
	}
	board_console_printf("GPSR_TC275: PASS host=" HOST_MODE " pulses=%u\n", GATE_PULSES);
	return AMP_OK;
}
#endif

static int connect(struct amp_peer *peer, ulmk_notif_t events)
{
	struct amp_message msg;
	void *shm;
	int rc;

	shm = ulmk_mem_map_resource(ULMK_RESOURCE_ID_AMP_RING, MAP_RW);
	if (!shm || !ulmk_mem_map_resource(ULMK_RESOURCE_ID_AMP_TIME, TIME_PERMS)) {
		return AMP_DENIED;
	}
#ifdef GATE_DUAL
	rc = dual_boot_wait(events);
#else
	board_console_printf("AMP: CPU2 stage=%u\n", GATE_TRACE);
	rc = mailbox_gate(events);
#endif
	if (rc != AMP_OK) {
		return rc;
	}
	rc = amp_link_init(&peer->link, shm, STREAM_OFFSET, GATE_DEPTH, STM2_TIM0 | 1u, NULL);
	if (rc != AMP_OK) {
		return rc;
	}
	rc = amp_import(peer, 0, 1, UINT32_MAX, 1u);
	if (rc == AMP_OK) {
		rc = amp_connect(peer);
	}
	if (rc == AMP_OK) {
		rc = kick_wait(events);
	}
	if (rc != AMP_OK) {
		board_console_printf("AMP: HELLO rc=%d stage=%u\n", rc, GATE_TRACE);
		return rc;
	}
	/* CPU2 publishes both frames before sending a single doorbell. */
	if (amp_recv(&peer->link, &msg) != AMP_OK || msg.type != AMP_OFFER ||
	    msg.slot || msg.seq || msg.service || msg.op != 1 || msg.count != 1 ||
	    msg.words[0] != UINT32_MAX || amp_dispatch(peer, &msg) != AMP_OK ||
	    amp_recv(&peer->link, &msg) != AMP_OK || msg.type != AMP_READY ||
	    msg.slot || msg.seq || msg.service || msg.op || msg.count ||
	    amp_dispatch(peer, &msg) != AMP_OK || peer->state != AMP_RUNNING) {
		return AMP_PROTOCOL;
	}
	return AMP_OK;
}

static int echo(struct amp_peer *peer, ulmk_notif_t events, uint32_t seq,
		bool rpc, uint32_t *dt)
{
	/* Separate slots prevent reusing a session/slot/sequence tuple. */
	struct amp_message msg = {
		.type = AMP_REQUEST, .session = peer->link.session, .seq = seq,
		.slot = rpc ? 0u : 1u,
		.op = 1u + seq % 31u, .count = AMP_WORDS
	};
	struct amp_message reply;
	struct amp_ticket ticket;
	uint32_t start;
	uint32_t j;
	int rc;

	for (j = 0; j < AMP_WORDS; j++) {
		msg.words[j] = (seq << 16) ^ (0xabcdef01u + j);
	}
	start = STM2_TIM0;
	if (rpc) {
		rc = amp_submit(peer, msg.slot, 0, msg.op, msg.words, AMP_WORDS,
				start, ULMK_BOARD_FSTM_HZ, &ticket);
	} else {
		rc = amp_send(&peer->link, &msg);
	}
	if (rc == AMP_OK) {
		rc = kick_wait(events);
	}
	if (rc == AMP_OK) {
		rc = amp_recv(&peer->link, &reply);
	}
	if (rpc && rc == AMP_OK) {
		rc = amp_dispatch(peer, &reply);
		if (rc == AMP_OK) {
			rc = amp_collect(peer, &ticket, STM2_TIM0, &reply);
		}
	}
	*dt = STM2_TIM0 - start;
	if (rc != AMP_OK) {
		return rc;
	}
	if (reply.type != AMP_REPLY || reply.seq != seq ||
	    reply.slot != msg.slot || reply.op != msg.op || reply.service != 0 ||
	    reply.count != AMP_WORDS || reply.status != AMP_OK) {
		return AMP_PROTOCOL;
	}
	for (j = 0; j < AMP_WORDS; j++) {
		if (reply.words[j] != msg.words[j]) {
			return AMP_PROTOCOL;
		}
	}
	return AMP_OK;
}

static void report_rtt(const char *name, uint32_t *samples, uint32_t n)
{
	uint32_t dt;
	uint32_t i;
	uint32_t j;

	for (i = 1; i < n; i++) {
		dt = samples[i];
		for (j = i; j && samples[j - 1] > dt; j--) {
			samples[j] = samples[j - 1];
		}
		samples[j] = dt;
	}
	board_console_printf("AMP " HOST_MODE " %s: RTT ticks n=%u hz=%u "
			     "p50=%u p95=%u p99=%u max=%u pp=%u\n",
			     name, n, ULMK_BOARD_FSTM_HZ, samples[RANK_INDEX(n, 50)],
			     samples[RANK_INDEX(n, 95)], samples[RANK_INDEX(n, 99)],
			     samples[n - 1], samples[n - 1] - samples[0]);
}

static int ping_pong(struct amp_peer *peer, ulmk_notif_t events, bool rpc)
{
	uint32_t samples[ROUNDS];
	uint32_t i;
	int rc;

	for (i = 0; i < ROUNDS; i++) {
		rc = echo(peer, events, i + 1, rpc, &samples[i]);
		if (rc != AMP_OK) {
			board_console_printf("AMP: seq=%u stage=%u\n", i + 1, GATE_TRACE);
			return rc;
		}
	}
	report_rtt(rpc ? "rpc" : "direct", samples, ROUNDS);
	return AMP_OK;
}

static int ipc_baseline(void)
{
	uint32_t samples[ROUNDS];
	ulmk_msg_t msg;
	uint32_t start;
	uint32_t i;
	uint32_t j;
	int rc;

	_Static_assert(ULMK_MSG_WORDS == AMP_WORDS, "IPC payload mismatch");
	for (i = 0; i < ROUNDS; i++) {
		msg.label = 1u + (i + 1u) % 31u;
		for (j = 0; j < AMP_WORDS; j++) {
			msg.words[j] = ((i + 1u) << 16) ^ (0xabcdef01u + j);
		}
		start = STM2_TIM0;
		rc = ulmk_ep_call_timeout(witness_ep, &msg, 1000);
		samples[i] = STM2_TIM0 - start;
		if (rc != ULMK_OK || msg.label != 1u + (i + 1u) % 31u) {
			return AMP_IO;
		}
		for (j = 0; j < AMP_WORDS; j++) {
			if (msg.words[j] != (((i + 1u) << 16) ^ (0xabcdef01u + j))) {
				return AMP_PROTOCOL;
			}
		}
	}
	report_rtt(IPC_PATH, samples, ROUNDS);
	return AMP_OK;
}

#ifndef GATE_DUAL
static int pace_wait(ulmk_notif_t events, uint32_t target)
{
	uint32_t bits;
	int rc;

	if ((int32_t)(target - STM2_TIM0) < (int32_t)STM_LEAD) {
		return AMP_TIMEOUT;
	}
	STM2_CMP0 = target;
	STM2_ICR = STM_CMP0EN;
	rc = ulmk_notif_wait_timeout(events, 1u << PACE_BIT, &bits, 1000u);
	STM2_ICR = 0;
	STM2_ISCR = STM_CMP0IRR;
	__asm__ volatile("dsync" ::: "memory");
	if (rc != ULMK_OK || bits != (1u << PACE_BIT)) {
		return rc == ULMK_ETIMEOUT ? AMP_TIMEOUT : AMP_IO;
	}
	return ulmk_irq_ack(PACE_IRQ) == ULMK_OK ? AMP_OK : AMP_IO;
}

static int open_stream(struct amp_peer *peer, ulmk_notif_t events, struct amp_stream *stream)
{
	const struct amp_stream_config profile = stream_profile();
	struct amp_ticket ticket;
	struct amp_message msg;
	int rc;

	rc = amp_stream_init(stream, peer->link.base + STREAM_OFFSET, STREAM_BYTES,
			     peer->link.session, &profile, NULL);
	if (rc == AMP_OK) {
		rc = amp_submit(peer, 0, 0, STREAM_OP, NULL, 0, STM2_TIM0,
				ULMK_BOARD_FSTM_HZ, &ticket);
	}
	if (rc == AMP_OK) {
		rc = kick_wait(events);
	}
	if (rc == AMP_OK) {
		rc = amp_recv(&peer->link, &msg);
	}
	if (rc == AMP_OK) {
		rc = amp_dispatch(peer, &msg);
	}
	if (rc == AMP_OK) {
		rc = amp_collect(peer, &ticket, STM2_TIM0, &msg);
	}
	if (rc != AMP_OK) {
		return rc;
	}
	return msg.count ? AMP_PROTOCOL : msg.status;
}

/* Interleaved signed PCM16 LE, with opposite slopes on the two channels. */
static uint32_t fill_pcm(struct amp_stream_block *block)
{
	uint32_t i;
	int32_t sum = 0;

	for (i = 0; i < STREAM_FRAMES; i++) {
		uint8_t *p = block->data + 4u * i;
		int32_t left = (int32_t)((block->sequence - 1u) * STREAM_FRAMES + i);
		int32_t right = -left / 2;

		p[0] = (uint8_t)left;
		p[1] = (uint8_t)((uint16_t)left >> 8);
		p[2] = (uint8_t)right;
		p[3] = (uint8_t)((uint16_t)right >> 8);
		sum += left + right;
	}
	return (uint32_t)sum;
}

struct stream_run {
	struct amp_stream stream;
	uint32_t rtt[STREAM_ROUNDS];
	uint32_t first;
	uint32_t last;
	uint32_t jitter;
	uint32_t late;
	uint32_t max_release;
	uint32_t gaps;
	uint32_t missed;
	uint16_t credits;
};

static void record_period(struct stream_run *run, uint32_t seq, uint32_t published)
{
	uint32_t delta;
	uint32_t err;

	if (seq == 1) {
		run->first = published;
	} else {
		delta = published - run->last;
		err = delta > STREAM_PERIOD ? delta - STREAM_PERIOD : STREAM_PERIOD - delta;
		if (err > run->jitter) {
			run->jitter = err;
		}
	}
	run->last = published;
}

static int stream_block(struct stream_run *run, struct amp_peer *peer,
			ulmk_notif_t events, uint32_t seq, uint32_t target)
{
	struct amp_stream_block block;
	struct amp_message msg;
	uint32_t capture;
	uint32_t published;
	uint32_t end;
	uint32_t sum;
	int rc;

	rc = pace_wait(events, target);
	if (rc != AMP_OK) {
		return rc;
	}
	capture = STM2_TIM0;
	rc = amp_stream_acquire(&run->stream, seq, capture, capture, &block);
	if (rc != AMP_OK) {
		return rc;
	}
	sum = fill_pcm(&block);
	published = STM2_TIM0;
	rc = amp_stream_publish(&run->stream, &block, published);
	if (rc == AMP_OK) {
		rc = kick_wait(events);
	}
	if (rc == AMP_OK) {
		rc = amp_recv(&peer->link, &msg);
	}
	if (rc == AMP_OK) {
		rc = amp_stream_credits(&run->stream, &run->credits);
	}
	end = STM2_TIM0;
	if (rc != AMP_OK) {
		return rc;
	}
	if (msg.type != AMP_EVENT || msg.service || msg.op != STREAM_OP || msg.status ||
	    msg.count != AMP_WORDS || amp_dispatch(peer, &msg) != AMP_OK ||
	    msg.words[0] != seq || msg.words[1] != sum || msg.words[2] != seq ||
	    run->credits != GATE_DEPTH) {
		return AMP_PROTOCOL;
	}
	run->rtt[seq - 1] = end - published;
	run->late += end - target > STREAM_PERIOD;
	run->gaps = msg.words[3];
	run->missed = msg.words[4];
	run->max_release = msg.words[5];
	record_period(run, seq, published);
	return AMP_OK;
}

static int stream_gate(struct amp_peer *peer, ulmk_notif_t events)
{
	struct stream_run run = { 0 };
	uint32_t target;
	uint32_t i;
	int rc;

	rc = open_stream(peer, events, &run.stream);
	if (rc != AMP_OK) {
		return rc;
	}
	target = STM2_TIM0;
	for (i = 1; i <= STREAM_ROUNDS; i++) {
		target += STREAM_PERIOD;
		rc = stream_block(&run, peer, events, i, target);
		if (rc != AMP_OK) {
			board_console_printf("AMP: stream failed seq=%u verified=%u "
					     "overruns=%u stage=%u\n",
					     i, i - 1u, run.stream.stats.overruns, GATE_TRACE);
			return rc;
		}
	}
	report_rtt("stream", run.rtt, STREAM_ROUNDS);
	board_console_printf("AMP: stream blocks=%u credits=%u gaps=%u drops=%u overruns=%u "
			     "misses=%u late=%u\n", run.stream.stats.blocks,
			     (uint32_t)run.credits, run.gaps, run.stream.stats.dropped,
			     run.stream.stats.overruns, run.missed, run.late);
	board_console_printf("AMP: period=%u span=%u jitter_max=%u release_max=%u ticks\n",
			     STREAM_PERIOD, run.last - run.first, run.jitter, run.max_release);
	return run.gaps || run.missed || run.late ? AMP_PROTOCOL : AMP_OK;
}

static int paced_stream(struct amp_peer *peer, ulmk_notif_t events)
{
	int rc;

	STM2_ICR = 0;
	STM2_ISCR = STM_CMP0IRR;
	STM2_CMCON = 0x1fu;
	if (ulmk_irq_bind_hw(PACE_IRQ, events, PACE_BIT,
			     ULMK_BOARD_SRC_STM2_SR0) != ULMK_OK ||
	    ulmk_irq_enable(PACE_IRQ) != ULMK_OK) {
		return AMP_IO;
	}
	rc = stream_gate(peer, events);
	return ulmk_irq_disable(PACE_IRQ) == ULMK_OK ? rc : AMP_IO;
}
#endif

static void driver(void *arg)
{
	struct amp_peer peer = { 0 };
	ulmk_notif_t events;
	ulmk_tid_t sender;
	ulmk_msg_t msg;
	uint32_t result;
	int rc;

	(void)arg;
	events = ulmk_notif_create();
	if (events == ULMK_NOTIF_INVALID ||
	    ulmk_ep_recv(gate_ep, &msg, &sender) != ULMK_OK ||
	    sender != owner || msg.label != 1 ||
	    ulmk_ep_reply(sender, &msg) != ULMK_OK) {
		board_console_puts("AMP_TC275: FAIL start IPC\n");
		ulmk_thread_exit();
	}
	if (!check_witness(1)) {
		board_console_puts("AMP_TC275: FAIL IPC before AMP\n");
		ulmk_thread_exit();
	}
	if (gpsr_open(GPSR_CPU0_CPU2, events) != ULMK_OK) {
		board_console_puts("AMP_TC275: FAIL IRQ setup\n");
		ulmk_thread_exit();
	}
	/* Even a driver with IRQ rights must go through the binding owner. */
	ULMK_SYSCALL_0(ULMK_SYS_IRQ_KICK, result);
	if ((int32_t)result != ULMK_EPERM) {
		board_console_puts("AMP_TC275: FAIL GPSR ownership\n");
		ulmk_thread_exit();
	}
	rc = connect(&peer, events);
	if (rc == AMP_OK) {
		board_console_puts("AMP: HELLO OFFER READY service=0\n");
		rc = ipc_baseline();
	}
	if (rc == AMP_OK) {
		rc = ping_pong(&peer, events, false);
	}
	if (rc == AMP_OK) {
		rc = ping_pong(&peer, events, true);
	}
	if (rc == AMP_OK) {
#ifdef GATE_DUAL
		rc = dual_check_ipc(2u * ROUNDS);
#else
		rc = paced_stream(&peer, events);
#endif
	}
	if (gpsr_close(GPSR_CPU0_CPU2) != ULMK_OK) {
		rc = AMP_IO;
	}
	if (rc == AMP_OK) {
		if (!check_witness(ROUNDS + 2)) {
			rc = AMP_OFFLINE;
		} else {
			board_console_printf("AMP: CPU0 <-> CPU%u IPC before+after OK\n", IPC_CPU);
		}
	}
	if (rc == AMP_OK) {
		board_console_puts("AMP_TC275: PASS host=" HOST_MODE " remote=CPU2\n");
	} else {
		amp_disconnect(&peer);
		board_console_printf("AMP_TC275: FAIL rc=%d\n", rc);
	}
	ulmk_thread_exit();
}

static ulmk_tid_t start_driver(void)
{
	ulmk_thread_attr_t attr = {
		.name = "amp2", .entry = driver, .priority = 2u, .stack_size = 8192u,
		.privilege = ULMK_PRIV_DRIVER,
		.caps = GATE_CAPS,
		.resource_mask = GATE_RESOURCES
	};

	gate_ep = ulmk_ep_create();
	owner = ulmk_thread_self();
	if (gate_ep == ULMK_EP_INVALID || owner == ULMK_TID_INVALID) {
		return ULMK_TID_INVALID;
	}
	return ulmk_thread_create(&attr);
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	bool available = (info->resource_mask & GATE_RESOURCES) == GATE_RESOURCES;
	ulmk_msg_t msg = { .label = 1 };
	ulmk_tid_t client;

	if (board_console_start(info) == ULMK_TID_INVALID) {
		ulmk_thread_exit();
	}
	ulmk_tick_start();
	if (ulmk_sleep_ms(1500) != ULMK_OK) {
		board_console_puts("AMP_TC275: FAIL clock\n");
		ulmk_thread_exit();
	}
	if (!available) {
		board_console_puts("AMP_TC275: FAIL CPU2 boot guard or ELF\n");
		ulmk_thread_exit();
	}
	if (!start_witness()) {
		board_console_puts("AMP_TC275: FAIL IPC witness\n");
		ulmk_thread_exit();
	}
	client = start_driver();
	if (client == ULMK_TID_INVALID ||
	    gpsr_init(GPSR_CPU0_CPU2, client) == ULMK_TID_INVALID) {
		board_console_puts("AMP_TC275: FAIL driver creation\n");
	} else if (ulmk_ep_call_timeout(gate_ep, &msg, 1000) != ULMK_OK) {
		board_console_puts("AMP_TC275: FAIL start command\n");
	}
	ulmk_thread_exit();
}
