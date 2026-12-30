/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <ulmk/microkernel.h>

static jmp_buf end_tx;
static jmp_buf end_rx;
static unsigned cpu;
static unsigned phase;
static bool missing_peer;

static int signal_peer(ulmk_notif_t notif, uint32_t bits);
static int wait_tx(ulmk_notif_t notif, uint32_t mask, uint32_t *bits);
static int wait_rx(ulmk_notif_t notif, uint32_t mask, uint32_t *bits, uint32_t ms);

#define ulmk_cpu_id() cpu
#define ulmk_notif_signal signal_peer
#define ulmk_notif_wait wait_tx
#define ulmk_notif_wait_timeout wait_rx
#define ulmk_thread_exit() longjmp(end_tx, 1)
#include <components/smp_can_demo/src/root_thread.c>

static ulmk_can_frame_t mailbox;
static ulmk_dev_t *opened[2];
static bool filtered;

int ulmk_device_open(const char *path, ulmk_dev_t *dev)
{
	assert(!strcmp(path, "/dev/can0"));
	assert((cpu == 0u && phase == 0u) || (cpu == 1u && phase == 3u));
	assert(!cpu || dev != opened[0]);
	*dev = (ulmk_dev_t){
		.ep = 3u, .class = ULMK_DEV_CLASS_CAN, .flags = ULMK_DEV_F_PURE,
	};
	opened[cpu] = dev;
	return ULMK_OK;
}

int ulmk_can_set_filter(const ulmk_dev_t *dev, uint32_t id, uint32_t mask)
{
	assert(!cpu && phase == 0u && dev == opened[0] && !filtered);
	assert(id == 0x321u && mask == 0x7ffu);
	filtered = true;
	return ULMK_OK;
}

int ulmk_can_send(const ulmk_dev_t *dev, const ulmk_can_frame_t *frame)
{
	static const uint8_t expected[8] = { [4] = 0xc0u, 0xcau, 0xfeu };

	assert(!cpu && phase == 0u && dev == opened[0] && filtered);
	assert(frame->id == 0x321u && frame->dlc == sizeof(expected));
	assert(!memcmp(frame->data, expected, sizeof(expected)));
	mailbox = *frame;
	phase++;
	return ULMK_OK;
}

int ulmk_can_recv(const ulmk_dev_t *dev, ulmk_can_frame_t *frame)
{
	assert(cpu == 1u && phase == 3u && dev == opened[1]);
	assert(dev->ep == opened[0]->ep);
	*frame = mailbox;
	phase++;
	return ULMK_OK;
}

void board_console_puts(const char *text)
{
	(void)text;
	assert(0 && "unexpected CAN setup failure");
}

void board_console_printf(const char *fmt, ...)
{
	char line[160];
	va_list ap;
	int len;

	va_start(ap, fmt);
	len = vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	assert(len > 0 && (size_t)len < sizeof(line));
	/* HIL: CPU1 started printing between "CPU0 T" and "X id=0x321". */
	if (phase == 1u) {
		assert(strstr(line, "CPU0 TX id=0x321") && len > 20);
	} else if (phase == 4u) {
		assert(strstr(line, "CPU1 RX id=0x321"));
	} else if (phase == 5u) {
		assert(strstr(line, "CPU1 decoded seq=0 src_cpu=0"));
	} else {
		assert(missing_peer && phase == 3u && strstr(line, "handoff failed"));
	}
	phase++;
}

int board_leds_toggle(uint32_t led)
{
	assert(led == cpu);
	return ULMK_OK;
}

static int signal_peer(ulmk_notif_t notif, uint32_t bits)
{
	assert(bits == 1u && ((phase == 2u && notif == frame_ready) ||
			       (phase == 6u && notif == frame_consumed)));
	phase++;
	return ULMK_OK;
}

static int wait_tx(ulmk_notif_t notif, uint32_t mask, uint32_t *bits)
{
	assert(notif == frame_ready && mask == 1u);
	if (phase == 7u) {
		longjmp(end_rx, 1);
	}
	assert(phase == 3u);
	*bits = mask;
	return ULMK_OK;
}

static int wait_rx(ulmk_notif_t notif, uint32_t mask, uint32_t *bits, uint32_t ms)
{
	assert(notif == frame_consumed && mask == 1u && ms == 1000u);
	if (missing_peer) {
		return ULMK_ETIMEOUT;
	}
	cpu = 1u;
	if (!setjmp(end_rx)) {
		thr_rx_cpu1(NULL);
	}
	cpu = 0u;
	*bits = mask;
	return ULMK_OK;
}

int board_timer_sleep_us_checked(uint32_t us)
{
	assert(!missing_peer && phase == 7u && us == PERIOD_US);
	longjmp(end_tx, 1);
}

int main(void)
{
	frame_ready = 1u;
	frame_consumed = 2u;
	if (!setjmp(end_tx)) {
		thr_tx_cpu0(NULL);
	}
	assert(phase == 7u);
	phase = 0u;
	missing_peer = true;
	filtered = false;
	if (!setjmp(end_tx)) {
		thr_tx_cpu0(NULL);
	}
	assert(phase == 4u);
	puts("SMP CAN console handoff and peer timeout: PASS");
	return 0;
}
