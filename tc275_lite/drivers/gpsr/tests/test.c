/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <gpsr/_protocol.h>
#include <gpsr_route.h>

#ifdef ULMK_TRICORE_BOOT_CPU
_Static_assert(ULMK_BOARD_IRQ_KICK_SRC == 0xf0039044u && GPSR_TX == 0xf0039004u,
	       "CPU2 route");
#else
_Static_assert(ULMK_BOARD_IRQ_KICK_SRC == 0xf0039004u && GPSR_TX == 0xf0039044u,
	       "CPU0 route");
#endif

static const struct exchange {
	ulmk_tid_t sender;
	uint32_t label;
	int result;
} script[] = {
	{ 1, GPSR_KICK, ULMK_EINVAL },
	{ 2, GPSR_OPEN, ULMK_EPERM },
	{ 1, GPSR_OPEN, ULMK_EPERM },
	{ 1, GPSR_OPEN, ULMK_OK },
	{ 1, GPSR_OPEN, ULMK_EINVAL },
	{ 2, GPSR_KICK, ULMK_EPERM },
	{ 1, GPSR_KICK, ULMK_OK },
	{ 0, 0, 0 },
	{ 1, GPSR_CLOSE, ULMK_OK },
	{ 0, 0, 0 },
	{ 1, GPSR_OPEN, ULMK_EINVAL },
	{ 1, GPSR_KICK, ULMK_EINVAL }
};

static ulmk_thread_attr_t server;
static unsigned int step;
static unsigned int calls;
static unsigned int pulses;
static unsigned int signals;
static bool acked;
static bool enabled;
static bool bound;
static bool exhaust_notifs = true;

static int receive(ulmk_recv_or_notif_result_t *res)
{
	if (step == sizeof(script) / sizeof(*script)) {
		return ULMK_ECANCELED;
	}
	res->sender = script[step].sender;
	if (!res->sender) {
		res->notif_bits = GPSR_RX;
		++step;
		return 1;
	} else {
		res->msg.label = script[step].label;
		res->msg.words[0] = 12;
	}
	return ULMK_OK;
}

static int irq(int nr, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{
	assert(a == 10u);
	switch (nr) {
	case ULMK_SYS_IRQ_BIND_HW:
		assert(b == 11 && c == 0 && d == ULMK_BOARD_IRQ_KICK_SRC);
		assert(!bound);
		bound = true;
		break;
	case ULMK_SYS_IRQ_ENABLE:
		assert(bound && !enabled);
		if (script[step].result == ULMK_EPERM) {
			return ULMK_EPERM;
		}
		enabled = true;
		break;
	case ULMK_SYS_IRQ_ACK:
		assert(enabled && pulses == 1u);
		acked = true;
		break;
	case ULMK_SYS_IRQ_DISABLE:
		assert(enabled && signals == 1u);
		enabled = false;
		break;
	default:
		abort();
	}
	return ULMK_OK;
}

int mock_trap(int nr, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{
	ulmk_msg_t *msg = (ulmk_msg_t *)b;

	switch (nr) {
	case ULMK_SYS_EP_CREATE:
		return 8;
	case ULMK_SYS_EP_DESTROY:
		assert(exhaust_notifs && a == 8);
		exhaust_notifs = false;
		break;
	case ULMK_SYS_THREAD_SPAWN:
		server = *(ulmk_thread_attr_t *)a;
		assert(server.privilege == ULMK_PRIV_DRIVER && server.cpu == 0);
		assert(server.caps == ULMK_CAP_IRQ && !server.resource_mask);
		return 9;
	case ULMK_SYS_EP_CALL_TIMEOUT:
		assert(a == 8 && c == 1000 && msg->label == ++calls);
		assert(msg->words[0] == (calls == GPSR_OPEN ? 12u : 0u));
		msg->words[0] = (uint32_t)ULMK_EPERM;
		return calls == GPSR_CLOSE ? ULMK_ETIMEOUT : ULMK_OK;
	case ULMK_SYS_NOTIF_CREATE:
		return exhaust_notifs ? ULMK_NOTIF_INVALID : 11;
	case ULMK_SYS_EP_RECV_OR_NOTIF:
		assert(a == 8 && b == 11 && c == GPSR_RX);
		return receive((ulmk_recv_or_notif_result_t *)d);
	case ULMK_SYS_EP_REPLY:
		assert(a == script[step].sender);
		assert((int32_t)msg->words[0] == script[step].result);
		++step;
		break;
	case ULMK_BOARD_IRQ_KICK_TIN:
		assert(enabled && script[step].sender == 1);
		++pulses;
		break;
	case ULMK_SYS_NOTIF_SIGNAL:
		assert(a == 12 && b == GPSR_RX && acked);
		++signals;
		break;
	case ULMK_SYS_EXIT:
		assert(step == sizeof(script) / sizeof(*script));
		assert(!enabled && pulses == 1 && signals == 1);
		printf("GPSR mock RX=%x TX=%x PASS\n", ULMK_BOARD_IRQ_KICK_SRC, GPSR_TX);
		exit(0);
	default:
		return irq(nr, a, b, c, d);
	}
	return ULMK_OK;
}

int main(void)
{
	assert(gpsr_kick(0) == ULMK_EINVAL);
	assert(!gpsr_init(1, 1) && !gpsr_init(0, ULMK_TID_INVALID));
	assert(!gpsr_init(0, 1) && gpsr_kick(0) == ULMK_EINVAL);
	assert(gpsr_init(0, 1) == 9 && !gpsr_init(0, 2));
	assert(gpsr_kick(1) == ULMK_EINVAL);
	assert(gpsr_open(0, 12) == ULMK_EPERM);
	assert(gpsr_kick(0) == ULMK_EPERM);
	assert(gpsr_close(0) == ULMK_ETIMEOUT);
	server.entry(server.arg);
	abort();
}
