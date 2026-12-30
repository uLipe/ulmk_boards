/* SPDX-License-Identifier: MIT */
/* TC275: run the same workload with router CCNT or uninstrumented STM0. */
#include <stdint.h>
#include <ulmk/microkernel.h>
#include <ulmk_device.h>
#include <ulmk/linker.h>
#include <board_config.h>
#include <board_console.h>
#include <board_services.h>
#include <board_timer.h>

#define SAMPLES		128u
#define RW		(ULMK_PERM_READ | ULMK_PERM_WRITE)
#define VALID(h)	((uintptr_t)(h) > 16u && (uintptr_t)(h) < (uintptr_t)-16)

struct series {
	uint32_t nr;
	uint32_t values[SAMPLES + 1u];
};

/* Batch before printing: console IPC overwrites the caller's last sample. */
static ULMK_PRIVATE struct series rows[10];
static ULMK_PRIVATE volatile struct ulmk_syscall_wcet_slot root_slot;
#if BENCH_ROUTER
static ULMK_PRIVATE volatile struct ulmk_syscall_wcet_slot exit_slot;
#endif
static ULMK_PRIVATE ulmk_ep_t channel;
static ULMK_PRIVATE ulmk_notif_t finished;
static ULMK_PRIVATE volatile int sleep_rc;

static __attribute__((noreturn)) void fail(uint32_t line)
{
	board_console_printf("BENCH FAIL line=%u\n", line);
	ulmk_thread_exit();
}

#define CHECK(test) do { if (!(test)) { fail(__LINE__); } } while (0)

static inline uint32_t begin(volatile struct ulmk_syscall_wcet_slot *s)
{
#if BENCH_ROUTER
	return s->seq;
#else
	(void)s;
	return board_timer_now_ticks();
#endif
}

static inline uint32_t finish(volatile struct ulmk_syscall_wcet_slot *s,
			      uint32_t before, uint32_t nr)
{
#if BENCH_ROUTER
	CHECK(s->magic == ULMK_SYSCALL_WCET_MAGIC && s->nr == nr);
	CHECK(s->seq == before + 1u && s->delta > 0u);
	return s->delta;
#else
	(void)s;
	(void)nr;
	return board_timer_now_ticks() - before;
#endif
}

/* Each loop has a thread-private slot and sample index; index 0 is warmup. */
#define SAMPLE(row, id, expr) do {					\
	uint32_t start = begin(slot);					\
	uintptr_t result = (uintptr_t)(expr);				\
	uint32_t elapsed = finish(slot, start, ULMK_SYS_##id);		\
	rows[row].nr = ULMK_SYS_##id;					\
	rows[row].values[i] = elapsed;					\
	rc = result;							\
} while (0)

#define OK(row, id, expr) do {						\
	SAMPLE(row, id, expr);						\
	CHECK(rc == ULMK_OK);						\
} while (0)

static void emit(unsigned int row, const char *path)
{
	const uint32_t *v = rows[row].values;
	unsigned int j;

	for (j = 1u; j <= SAMPLES; j += 8u) {
		board_console_printf("B %u %s %u %u %u %u %u %u %u %u %u\n",
				     rows[row].nr, path, j, v[j], v[j + 1],
				     v[j + 2], v[j + 3], v[j + 4], v[j + 5],
				     v[j + 6], v[j + 7]);
	}
}

static void once(unsigned int row, const char *path)
{
	board_console_printf("B %u %s 1 %u\n", rows[row].nr, path, rows[row].values[1]);
}

static void queries(void)
{
	volatile struct ulmk_syscall_wcet_slot *slot = &root_slot;
	ulmk_tid_t self = ulmk_thread_self();
	uint32_t i;
	uintptr_t rc;

	CHECK(VALID(self));
	for (i = 0; i <= SAMPLES; i++) {
#if BENCH_ROUTER
		/* Binding resets seq, then the router publishes the bind itself. */
		CHECK(ulmk_wcet_bind(slot) == ULMK_OK);
		rows[0].nr = ULMK_SYS_WCET_BIND;
		rows[0].values[i] = finish(slot, 0u, ULMK_SYS_WCET_BIND);
#else
		uint32_t t = board_timer_now_ticks();

		rows[0].nr = 0u;
		rows[0].values[i] = board_timer_now_ticks() - t;
#endif
		SAMPLE(1, THREAD_SELF, ulmk_thread_self());
		CHECK(rc == self);
		OK(2, CPU_ID, ulmk_cpu_id());
		OK(3, YIELD, ulmk_thread_yield());
		OK(4, TICK_START, (ulmk_tick_start(), 0u));
		OK(5, SLEEP, ulmk_sleep_ms(1u));
		SAMPLE(6, THREAD_GET_PRIO, ulmk_thread_priority_get(ULMK_TID_INVALID));
		CHECK((int32_t)rc == ULMK_ESRCH);
	}
	emit(0, BENCH_ROUTER ? "bind" : "counter_pair");
	emit(1, "self");
	emit(2, "cpu0");
	emit(3, "no_peer");
	emit(4, "already_started");
	emit(5, "1ms");
	emit(6, "esrch");
}

static void sleeper(void *arg)
{
	(void)arg;
#if BENCH_ROUTER
	CHECK(ulmk_wcet_bind(&exit_slot) == ULMK_OK);
#endif
	sleep_rc = ulmk_sleep_ms(1000u);
	ulmk_thread_exit();
}

static void lifecycle(void)
{
	volatile struct ulmk_syscall_wcet_slot *slot = &root_slot;
	ulmk_thread_attr_t a = { .name = "worker", .entry = sleeper,
		.priority = 100u, .stack_size = 1024u, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_NONE };
	ulmk_tid_t target;
	uint32_t i;
	uintptr_t rc;

	for (i = 0; i <= SAMPLES; i++) {
		SAMPLE(0, THREAD_SPAWN, ulmk_thread_create(&a));
		target = rc;
		CHECK(VALID(target));
		OK(1, THREAD_SUSPEND, ulmk_thread_suspend(target));
		OK(2, THREAD_RESUME, ulmk_thread_resume(target));
		OK(3, THREAD_SET_PRIO, ulmk_thread_priority_set(target, 101u));
		SAMPLE(4, THREAD_GET_PRIO, ulmk_thread_priority_get(target));
		CHECK(rc == 101u);
		OK(5, PROC_GRANT_CAP, ulmk_cap_grant(target, ULMK_CAP_SPAWN));
		OK(6, EP_GRANT, ulmk_ep_grant(channel, target));
		OK(7, THREAD_KILL, ulmk_thread_kill(target));
	}
	emit(0, "no_caps");
	emit(1, "ready");
	emit(2, "suspended");
	emit(3, "ready");
	emit(4, "live");
	emit(5, "spawn");
	emit(6, "live");
	emit(7, "ready");
}

static void cancel_exit(void)
{
	volatile struct ulmk_syscall_wcet_slot *slot = &root_slot;
	ulmk_thread_attr_t a = { .name = "sleep", .entry = sleeper,
		.priority = 2u, .stack_size = 1024u, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_NONE };
	ulmk_tid_t target;
	uint32_t i;
	uintptr_t rc;

	/* CPU0: higher-priority child must block before create returns, and
	 * exit before cancel returns. Its sample outlives the child's stack. */
	for (i = 0; i <= SAMPLES; i++) {
		sleep_rc = ULMK_OK;
		target = ulmk_thread_create(&a);
		CHECK(VALID(target));
		OK(0, SLEEP_CANCEL, ulmk_sleep_cancel(target));
		CHECK(sleep_rc == ULMK_ECANCELED);
#if BENCH_ROUTER
		rows[1].nr = ULMK_SYS_EXIT;
		rows[1].values[i] = finish(&exit_slot, 2u, ULMK_SYS_EXIT);
#endif
	}
	emit(0, "preempt_exit");
#if BENCH_ROUTER
	emit(1, "observer");
#endif
}

static void memory(size_t size, const char *path, unsigned int occupied)
{
	volatile struct ulmk_syscall_wcet_slot *slot = &root_slot;
	ulmk_thread_attr_t a = { .name = "target", .entry = sleeper,
		.priority = 100u, .stack_size = 1024u, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_NONE };
	ulmk_tid_t target = ulmk_thread_create(&a);
	uint32_t i;
	uintptr_t rc;
	void *p;
	void *held[4];

	CHECK(VALID(target));
	CHECK(occupied <= 4u);
	for (i = 0; i < occupied; i++) {
		held[i] = ulmk_mem_map(NULL, 64u, RW, ULMK_MMAP_ANON);
		CHECK(held[i] != NULL);
	}
	for (i = 0; i <= SAMPLES; i++) {
		SAMPLE(0, MMAP, ulmk_mem_map(NULL, size, RW, ULMK_MMAP_ANON));
		p = (void *)rc;
		CHECK(p != NULL);
#if !BENCH_ROUTER
		{
			volatile uint32_t *word = p;
			uint32_t t = board_timer_now_ticks();

			*word = i;
			rows[4].nr = 0u;
			rows[4].values[i] = board_timer_now_ticks() - t;
			t = board_timer_now_ticks();
			*word = i + 1u;
			rows[5].nr = 0u;
			rows[5].values[i] = board_timer_now_ticks() - t;
			CHECK(*word == i + 1u);
		}
#endif
		OK(1, MEM_GRANT, ulmk_mem_grant(p, size, target, ULMK_PERM_READ));
		OK(2, MEM_REVOKE, ulmk_mem_revoke(p, target));
		OK(3, MUNMAP, ulmk_mem_unmap(p, size));
	}
	for (i = 0; i < occupied; i++) {
		CHECK(ulmk_mem_unmap(held[i], 64u) == ULMK_OK);
	}
	CHECK(ulmk_thread_kill(target) == ULMK_OK);
	emit(0, path);
	emit(1, path);
	emit(2, path);
	emit(3, path);
#if !BENCH_ROUTER
	if (size == 256u && !occupied) {
		emit(4, "first_store");
		emit(5, "second_store");
	}
#endif
}

static void notifications(void)
{
	volatile struct ulmk_syscall_wcet_slot *slot = &root_slot;
	ulmk_msg_t m = {0};
	ulmk_notif_t n;
	uint32_t bits;
	uint32_t i;
	uintptr_t rc;

	for (i = 0; i <= SAMPLES; i++) {
		SAMPLE(0, NOTIF_CREATE, ulmk_notif_create());
		n = rc;
		CHECK(VALID(n));
		OK(1, NOTIF_SIGNAL, ulmk_notif_signal(n, 7u));
		SAMPLE(2, NOTIF_POLL, ulmk_notif_poll(n, 1u));
		CHECK(rc == 1u);
		OK(3, NOTIF_WAIT, ulmk_notif_wait(n, 2u, &bits));
		CHECK(bits == 2u);
		SAMPLE(4, EP_RECV_OR_NOTIF,
		       ulmk_ep_recv_or_notif(channel, n, 4u, &m, NULL, &bits));
		CHECK(rc == 1u && bits == 4u);
		SAMPLE(5, NOTIF_WAIT_TIMEOUT, ulmk_notif_wait_timeout(n, 1u, &bits, 2u));
		CHECK((int32_t)rc == ULMK_ETIMEOUT);
		OK(6, NOTIF_DESTROY, ulmk_notif_destroy(n));
		SAMPLE(7, EP_CALL_TIMEOUT, ulmk_ep_call_timeout(channel, &m, 2u));
		CHECK((int32_t)rc == ULMK_ETIMEOUT);
	}
	emit(0, "new");
	emit(1, "no_waiter");
	emit(2, "pending");
	emit(3, "pending");
	emit(4, "pending");
	emit(5, "timeout");
	emit(6, "idle");
	emit(7, "timeout");
}

static void server(void *arg)
{
	volatile struct ulmk_syscall_wcet_slot private_slot;
	volatile struct ulmk_syscall_wcet_slot *slot = &private_slot;
	ulmk_tid_t sender;
	ulmk_msg_t m;
	ulmk_msg_t reply = { .label = 2u };
	uint32_t i;
	uintptr_t rc;

	CHECK(ulmk_cpu_id() == (uintptr_t)arg);
#if BENCH_ROUTER
	CHECK(ulmk_wcet_bind(slot) == ULMK_OK);
#else
	CHECK(board_timer_map_clock() == ULMK_OK);
#endif
	for (i = 0; i <= SAMPLES; i++) {
		OK(1, EP_RECV, ulmk_ep_recv(channel, &m, &sender));
		CHECK(m.label == 1u);
		OK(2, EP_REPLY_RECV, ulmk_ep_reply_recv(channel, sender, &reply, &m, &sender));
		CHECK(m.label == 3u);
		OK(3, EP_REPLY, ulmk_ep_reply(sender, &reply));
	}
	CHECK(ulmk_notif_signal(finished, 1u) == ULMK_OK);
	ulmk_thread_exit();
}

static void ipc(uint8_t cpu)
{
	volatile struct ulmk_syscall_wcet_slot *slot = &root_slot;
	ulmk_thread_attr_t a = { .name = "echo", .entry = server,
		.priority = 2u, .stack_size = 2048u, .privilege = ULMK_PRIV_DRIVER,
#if BENCH_ROUTER
		.caps = ULMK_CAP_NONE,
#else
		.caps = ULMK_CAP_MAP_PERIPH,
		.resource_mask = ULMK_BOARD_RESOURCE(STM0),
#endif
		.cpu = cpu, .arg = (void *)(uintptr_t)cpu };
	ulmk_msg_t m = {0};
	ulmk_tid_t tid;
	uint32_t bits;
	uint32_t i;
	uintptr_t rc;

	finished = ulmk_notif_create();
	CHECK(VALID(finished));
	tid = ulmk_thread_create(&a);
	CHECK(VALID(tid));
	CHECK(ulmk_ep_grant(channel, tid) == ULMK_OK);
	for (i = 0; i <= SAMPLES; i++) {
		m.label = 1u;
		OK(0, EP_CALL, ulmk_ep_call(channel, &m));
		CHECK(m.label == 2u);
		m.label = 3u;
		OK(4, EP_CALL_TIMEOUT, ulmk_ep_call_timeout(channel, &m, 100u));
		CHECK(m.label == 2u);
	}
	CHECK(ulmk_notif_wait_timeout(finished, 1u, &bits, 100u) == ULMK_OK);
	CHECK(ulmk_notif_destroy(finished) == ULMK_OK);
	for (i = 0; i < 5u; i++) {
		emit(i, cpu ? "remote" : "local");
	}
}

static void queued_client(void *arg)
{
	ulmk_msg_t m = {0};
	uint32_t bits;

	(void)arg;
	CHECK(ulmk_notif_wait(finished, 1u, &bits) == ULMK_OK);
	do {
		CHECK(ulmk_ep_call(channel, &m) == ULMK_OK);
	} while (m.label == 0u);
	ulmk_thread_exit();
}

static void queued(unsigned int depth, const char *path)
{
	volatile struct ulmk_syscall_wcet_slot *slot = &root_slot;
	ulmk_thread_attr_t a = { .name = "queued", .entry = queued_client,
		.priority = 2u, .stack_size = 1024u, .privilege = ULMK_PRIV_DRIVER,
		.caps = ULMK_CAP_NONE };
	ulmk_msg_t m;
	ulmk_tid_t tid;
	uint32_t i;
	uintptr_t rc;

	/* Each CPU0 client outranks root and requeues before reply returns. */
	finished = ulmk_notif_create();
	CHECK(VALID(finished));
	for (i = 0; i < depth; i++) {
		tid = ulmk_thread_create(&a);
		CHECK(VALID(tid));
		CHECK(ulmk_ep_grant(channel, tid) == ULMK_OK);
		CHECK(ulmk_notif_signal(finished, 1u) == ULMK_OK);
	}
	for (i = 0; i <= SAMPLES; i++) {
		OK(0, EP_RECV, ulmk_ep_recv(channel, &m, &tid));
		CHECK(m.label == 0u);
		OK(1, EP_REPLY, ulmk_ep_reply(tid, &m));
	}
	for (i = 0; i < depth; i++) {
		CHECK(ulmk_ep_recv(channel, &m, &tid) == ULMK_OK);
		m.label = 1u;
		CHECK(ulmk_ep_reply(tid, &m) == ULMK_OK);
	}
	CHECK(ulmk_notif_destroy(finished) == ULMK_OK);
	emit(0, path);
	emit(1, path);
}

static void endpoints(unsigned int occupied, const char *path)
{
	volatile struct ulmk_syscall_wcet_slot *slot = &root_slot;
	ulmk_ep_t held[8];
	ulmk_ep_t ep;
	uint32_t i;
	uintptr_t rc;

	for (i = 0; i < occupied; i++) {
		held[i] = ulmk_ep_create();
		CHECK(VALID(held[i]));
	}
	for (i = 0; i <= SAMPLES; i++) {
		SAMPLE(0, EP_CREATE, ulmk_ep_create());
		ep = rc;
		CHECK(VALID(ep));
		OK(1, EP_DESTROY, ulmk_ep_destroy(ep));
	}
	for (i = 0; i < occupied; i++) {
		CHECK(ulmk_ep_destroy(held[i]) == ULMK_OK);
	}
	emit(0, path);
	emit(1, path);
}

static bool unused_irq(void *data)
{
	(void)data;
	return true;
}

static void interrupts(void)
{
	volatile struct ulmk_syscall_wcet_slot *slot = &root_slot;
	ulmk_notif_t n = ulmk_notif_create();
	uintptr_t src = ULMK_BOARD_SRC_STM0_SR1;
	uint32_t i = 1u;
	uintptr_t rc;

	/* Soft bind/attach consume successive SRC slots. Only use the first
	 * two (unused I2C0 requests), once per boot, never enable them. */
	CHECK(VALID(n));
	OK(0, IRQ_BIND, ulmk_irq_bind(20u, n, 0u));
	SAMPLE(1, IRQ_ATTACH, ulmk_irq_attach(21u, unused_irq, NULL));
	CHECK(VALID(rc));
	CHECK(ulmk_irq_detach(21u) == ULMK_OK);
	once(0, "once");
	once(1, "once");
	for (i = 0; i <= SAMPLES; i++) {
		SAMPLE(2, IRQ_ATTACH_HW, ulmk_irq_attach_hw(22u, unused_irq, NULL, src));
		CHECK(VALID(rc));
		OK(3, IRQ_DETACH, ulmk_irq_detach(22u));
	}
	i = 1u;
	OK(4, IRQ_BIND_HW, ulmk_irq_bind_hw(23u, n, 1u, src));
	for (i = 0; i <= SAMPLES; i++) {
		OK(5, IRQ_ENABLE, ulmk_irq_enable(23u));
		OK(6, IRQ_ACK, ulmk_irq_ack(23u));
		OK(7, IRQ_DISABLE, ulmk_irq_disable(23u));
	}
	/* Bound notifications must stay alive until reset. */
	emit(2, "stm0_sr1");
	emit(3, "stm0_sr1");
	once(4, "once");
	emit(5, "stm0_sr1");
	emit(6, "stm0_sr1");
	emit(7, "stm0_sr1");
}

static void cache_unsupported(void)
{
	volatile struct ulmk_syscall_wcet_slot *slot = &root_slot;
	uint32_t buf[16] __attribute__((aligned(64)));
	uint32_t i;
	uintptr_t rc;

	for (i = 0; i <= SAMPLES; i++) {
		SAMPLE(0, DCACHE_CLEAN, ulmk_dcache_clean(buf, sizeof(buf)));
		CHECK((int32_t)rc == ULMK_ENOTSUP);
		SAMPLE(1, DCACHE_INVALIDATE, ulmk_dcache_invalidate(buf, sizeof(buf)));
		CHECK((int32_t)rc == ULMK_ENOTSUP);
		SAMPLE(2, DCACHE_CLEAN_INV, ulmk_dcache_clean_invalidate(buf, sizeof(buf)));
		CHECK((int32_t)rc == ULMK_ENOTSUP);
	}
	emit(0, "enotsup");
	emit(1, "enotsup");
	emit(2, "enotsup");
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_tid_t self;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	self = ulmk_thread_self();
	CHECK(ulmk_thread_priority_set(self, 3u) == ULMK_OK);
	channel = ulmk_ep_create();
	CHECK(VALID(channel));
	/* The HIL capture opens VCOM after OpenOCD releases the cores. */
	CHECK(ulmk_sleep_ms(1500u) == ULMK_OK);
	board_console_printf("BENCH %u %u %u %u %u\n", BENCH_ROUTER, BENCH_SMP,
			     ULMK_BOARD_FCPU_HZ, ULMK_BOARD_FSTM_HZ, SAMPLES);
	queries();
	lifecycle();
	cancel_exit();
	notifications();
	endpoints(0u, "base");
	endpoints(8u, "plus8");
	memory(64u, "anon64", 0u);
	memory(256u, "anon256", 0u);
	memory(1024u, "anon1024", 0u);
	memory(256u, "anon256_plus4", 4u);
	queued(1u, "queued1");
	queued(4u, "queued4");
	ipc(0u);
#if BENCH_SMP
	ipc(1u);
#endif
	cache_unsupported();
	interrupts();
	CHECK(ulmk_ep_destroy(channel) == ULMK_OK);
	board_console_puts("BENCH PASS\n");
	ulmk_thread_exit();
}
