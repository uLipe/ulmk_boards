/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>
#include <i2c.h>
#include <i2c/_protocol.h>
#include <pinmux.h>
#include <pwm.h>
#include <pwm/_protocol.h>
#include <ulmk/i2c.h>
#include <ulmk/pwm.h>

/* Run the actual server loops on their own stacks. Only syscalls are switched. */
static ucontext_t caller;
static ucontext_t server;
static uint8_t stack[65536];
static ulmk_thread_attr_t attrs;
static ulmk_msg_t *pending;
static bool fail_map;
static bool fail_pad;
static uint32_t fail_syscall;
static unsigned int binds;
static unsigned int calls;
static unsigned int waits;
static unsigned int acks;
static unsigned int fault_at;
static bool timeout;
static bool combined;

#ifdef TEST_TC275
#include <Gtm/Std/IfxGtm_Tom.h>
#include <I2c/Std/IfxI2c.h>

#define DONE	(1u << IFX_I2C_PIRQSS_TX_END_OFF)
#define NO_ACK	(1u << IFX_I2C_PIRQSS_NACK_OFF)
#define ARB	(1u << IFX_I2C_PIRQSS_AL_OFF)
#define COUNT(n) (n)
#define I2C_XFER_MAX	8u
#define I2C_IRQ	ULMK_BOARD_IRQ_I2C0_P
static Ifx_GTM gtm;
static Ifx_I2C i2c;

static uintptr_t map(uintptr_t address, size_t size)
{
	if (address == ULMK_DT_GTM_BASE) {
		assert(size == ULMK_DT_GTM_SIZE);
		assert(attrs.resource_mask == ULMK_BOARD_RESOURCE(GTM));
		return (uintptr_t)&gtm;
	}
	assert(address == ULMK_DT_I2C0_BASE && size == ULMK_DT_I2C0_SIZE);
	assert(attrs.resource_mask == ULMK_BOARD_RESOURCE(I2C0));
	return (uintptr_t)&i2c;
}

static void check_pwm(uint8_t n, uint32_t ticks, unsigned int permille)
{
	Ifx_GTM_TOM_CH *ch = IfxGtm_Tom_Ch_getChannelPointer(&gtm.TOM[0], 12u + n);

	assert(ch->CM0.U == ticks && ch->SR0.U == ticks);
	assert(ch->CM1.U == ticks * permille / 1000u && ch->SR1.U == ch->CM1.U);
}
#else
#include <board_ll.h>
#include <dma.h>

#define DONE	I2C_ISR_STOPF
#define NO_ACK	I2C_ISR_NACKF
#define ARB	I2C_ISR_ARLO
#define COUNT(n) ULMK_OK
#define I2C_XFER_MAX	16u
#define I2C_IRQ	ULMK_BOARD_IRQ_I2C3_EV
static TIM_TypeDef timers[2];
static I2C_TypeDef i2c;
static uint32_t early_status;
static bool fail_rx;
static int dma_result;
static size_t armed;
static unsigned int closed;

static uintptr_t map(uintptr_t address, size_t size)
{
	if (address == ULMK_DT_I2C3_BASE) {
		assert(size == ULMK_DT_I2C3_SIZE);
		assert(attrs.resource_mask == (UINT64_C(1) << ULMK_RESOURCE_ID_I2C3));
		return (uintptr_t)&i2c;
	}
	assert(attrs.resource_mask == ((UINT64_C(1) << ULMK_RESOURCE_ID_TIM12) |
				       (UINT64_C(1) << ULMK_RESOURCE_ID_TIM4)));
	if (address == ULMK_DT_TIM12_BASE) {
		assert(size == ULMK_DT_TIM12_SIZE);
		return (uintptr_t)&timers[0];
	}
	assert(address == ULMK_DT_TIM4_BASE && size == ULMK_DT_TIM4_SIZE);
	return (uintptr_t)&timers[1];
}

static void check_pwm(uint8_t n, uint32_t ticks, unsigned int permille)
{
	TIM_TypeDef *tim = &timers[n];
	uint32_t period = tim->ARR + 1u;

	assert(period * (tim->PSC + 1u) == ticks);
	assert((n ? tim->CCR2 : tim->CCR1) == period * permille / 1000u);
}

ulmk_tid_t dma_init(void)
{
	return 77u;
}

int dma_channel_open(uint8_t slot, uint8_t req, uint32_t flags)
{
	if (slot == ULMK_BOARD_DMA_SLOT_I2C_RX) {
		assert(req == ULMK_BOARD_DMAMUX_I2C3_RX && flags == DMA_FLAG_MINC);
		return fail_rx ? ULMK_EPERM : ULMK_OK;
	}
	assert(slot == ULMK_BOARD_DMA_SLOT_I2C_TX && req == ULMK_BOARD_DMAMUX_I2C3_TX);
	assert(flags == (DMA_FLAG_MINC | DMA_FLAG_DIR_M2P));
	return ULMK_OK;
}

int dma_channel_close(uint8_t slot)
{
	assert(slot == ULMK_BOARD_DMA_SLOT_I2C_TX);
	closed++;
	return ULMK_OK;
}

int dma_arm(uint8_t slot, uintptr_t reg, const void *data, size_t len)
{
	bool read = slot == ULMK_BOARD_DMA_SLOT_I2C_RX;

	assert(!armed && !i2c.CR2);
	assert(i2c.ISR == (combined && read ? I2C_ISR_TC | I2C_ISR_BUSY : 0u));
	assert(reg == ULMK_DT_I2C3_BASE + (read ? 0x24u : 0x28u));
	assert((data == NULL) == read && len && len <= DMA_XFER_MAX);
	armed = len;
	return ULMK_OK;
}

int dma_wait(uint8_t slot, void *out, size_t len, uint32_t timeout_ms)
{
	bool read = slot == ULMK_BOARD_DMA_SLOT_I2C_RX;

	assert(timeout_ms == 10u && armed && len == (read ? armed : 0u));
	assert(i2c.CR2 == (0x70u | I2C_CR2_START | (combined && !read ? 0u : I2C_CR2_AUTOEND) |
			    (armed << 16) | (read ? I2C_CR2_RD_WRN : 0u)));
	if (read) {
		memset(out, 0x5a, len);
	}
	armed = 0u;
	i2c.ISR = early_status;
	return dma_result;
}

static void check_timing(uint32_t hz)
{
	uint32_t timing = i2c.TIMINGR;
	uint32_t scale = 1u + (timing >> I2C_TIMINGR_PRESC_Pos);
	uint32_t low = scale * (1u + (timing & 255u));
	uint32_t high = scale * (1u + ((timing >> I2C_TIMINGR_SCLH_Pos) & 255u));
	uint32_t setup = scale * (1u + ((timing >> I2C_TIMINGR_SCLDEL_Pos) & 15u));
	uint32_t hold = scale * ((timing >> I2C_TIMINGR_SDADEL_Pos) & 15u);
	uint32_t limit = ULMK_BOARD_FAPB1_HZ / hz;

	/* 120 MHz clocks: min sync per edge is six filter + two sync clocks. */
	assert(low + high + 16u >= limit && low + high + 16u <= limit + scale);
	assert(low >= (hz == 100000u ? 564u : 156u));
	assert(high >= (hz == 100000u ? 480u : 72u));
	assert(setup >= (hz == 100000u ? 150u : 48u));
	assert(hold >= 27u && hold <= (hz == 100000u ? 258u : 36u));
	assert(i2c.CR1 & I2C_CR1_STOPIE);
	assert(!(i2c.CR1 & (I2C_CR1_ANFOFF | I2C_CR1_DNF)));
}
#endif

static uint32_t fault;

int pinmux_config(uint8_t n, const pinmux_cfg_t *cfg)
{
	assert(!n && cfg->dir == PINMUX_DIR_OUT && cfg->alt);
	if (attrs.caps & ULMK_CAP_IRQ) {
		assert(cfg->flags & PINMUX_F_OPENDRAIN);
	}
	return fail_pad ? ULMK_EPERM : ULMK_OK;
}

static int complete(void)
{
	uint32_t status;

	waits++;
	if (timeout) {
		return ULMK_ETIMEOUT;
	}
	status = waits == fault_at ? fault : DONE;
#ifdef TEST_TC275
	if (combined) {
		assert(!i2c.ADDRCFG.B.SOPE);
		if (i2c.ENDDCTRL.B.SETEND || status != DONE) {
			i2c.BUSSTAT.B.BS = IfxI2c_BusStatus_idle;
		} else if (i2c.BUSSTAT.B.BS == IfxI2c_BusStatus_idle) {
			assert(i2c.TPSCTRL.B.TPS == 2u && i2c.TXD.U == 0x170u);
			i2c.BUSSTAT.B.BS = IfxI2c_BusStatus_busyMaster;
		} else {
			assert(i2c.TXD.U == 0x71u);
		}
	}
	i2c.PIRQSS.U = status;
	i2c.FFSSTAT.B.FFS = 2u;
	i2c.RXD.U = 0x5a5a5a5au;
#else
	if (combined && !(i2c.CR2 & I2C_CR2_RD_WRN)) {
		assert(!(i2c.CR2 & I2C_CR2_AUTOEND) && (i2c.CR1 & I2C_CR1_TCIE));
		if (status == DONE) {
			status = I2C_ISR_TC | I2C_ISR_BUSY;
		}
	} else {
		assert(i2c.CR2 & I2C_CR2_AUTOEND);
	}
	i2c.ISR = status;
#endif
	return ULMK_OK;
}

static void acknowledge(void)
{
	acks++;
#ifdef TEST_TC275
	if (i2c.ENDDCTRL.B.SETEND) {
		assert(combined && !(i2c.PIRQSS.U & ARB));
		i2c.ENDDCTRL.U = 0u;
	}
	i2c.PIRQSS.U &= ~i2c.PIRQSC.U;
	assert(!i2c.PIRQSS.U);
	i2c.PIRQSC.U = 0u;
#else
	assert(!(i2c.CR2 & I2C_CR2_STOP));
	i2c.ISR &= ~i2c.ICR;
	assert(!(i2c.CR1 & I2C_CR1_TCIE));
	assert(!i2c.ISR || (combined && i2c.ISR == (I2C_ISR_TC | I2C_ISR_BUSY)));
	i2c.CR2 = 0u;
	i2c.ICR = 0u;
#endif
}

static void start(void)
{
	attrs.entry(attrs.arg);
	abort();
}

static void check_enabled(uint8_t n, bool enabled)
{
#ifdef TEST_TC275
	uint32_t shift = 2u * (4u + n);
	uint32_t state = enabled ? 2u : 1u;

	assert(((gtm.TOM[0].TGC1_ENDIS_STAT.U >> shift) & 3u) == state);
	assert(((gtm.TOM[0].TGC1_OUTEN_STAT.U >> shift) & 3u) == state);
#else
	uint32_t bit = n ? TIM_CCER_CC2E : TIM_CCER_CC1E;

	assert(!!(timers[n].CCER & bit) == enabled);
	assert(!!(timers[n].CR1 & TIM_CR1_CEN) == enabled);
#endif
}

uint32_t test_syscall(uint32_t nr, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{
	if (nr == fail_syscall) {
		return ULMK_EPERM;
	}
	switch (nr) {
	case ULMK_SYS_EP_CREATE:
		return 10u;
	case ULMK_SYS_THREAD_SPAWN:
		attrs = *(ulmk_thread_attr_t *)a;
		assert(attrs.privilege == ULMK_PRIV_DRIVER && attrs.caps & ULMK_CAP_MAP_PERIPH);
		assert(getcontext(&server) == 0);
		server.uc_stack.ss_sp = stack;
		server.uc_stack.ss_size = sizeof(stack);
		makecontext(&server, start, 0);
		return 42u;
	case ULMK_SYS_EP_CALL:
	case ULMK_SYS_EP_CALL_TIMEOUT:
		assert(a == 10u && !pending);
		calls++;
		pending = (ulmk_msg_t *)b;
		assert(swapcontext(&caller, &server) == 0);
		pending = NULL;
		break;
	case ULMK_SYS_EP_RECV:
		assert(a == 10u && pending);
		*(ulmk_msg_t *)b = *pending;
		*(ulmk_tid_t *)c = 1u;
		break;
	case ULMK_SYS_EP_REPLY:
		assert(a == 1u);
		*pending = *(ulmk_msg_t *)b;
		assert(swapcontext(&server, &caller) == 0);
		break;
	case ULMK_SYS_MMAP:
		assert(d == ULMK_MMAP_PERIPH);
		if (fail_map) {
			return ULMK_EPERM;
		}
		return map(a, b);
	case ULMK_SYS_NOTIF_CREATE:
		return 3u;
	case ULMK_SYS_IRQ_BIND_HW:
		assert(a == I2C_IRQ && b == 3u && !c && d && !binds);
		binds++;
		break;
	case ULMK_SYS_NOTIF_WAIT_TIMEOUT:
		assert(a == 3u && b == 1u && d == 5u);
		*(uint32_t *)c = 1u;
		return complete();
	case ULMK_SYS_IRQ_ACK:
		assert(a == I2C_IRQ);
		acknowledge();
		break;
	case ULMK_SYS_IRQ_DISABLE:
	case ULMK_SYS_IRQ_ENABLE:
	case ULMK_SYS_NOTIF_POLL:
	case ULMK_SYS_NOTIF_DESTROY:
	case ULMK_SYS_EP_DESTROY:
	case ULMK_SYS_THREAD_KILL:
		break;
	default:
		abort();
	}
	return ULMK_OK;
}

static void test_pwm_class(uint32_t ticks)
{
	ulmk_dev_t dev = {
		.ep = g_pwm_ep, .class = ULMK_DEV_CLASS_I2C, .flags = ULMK_DEV_F_PURE,
	};
	unsigned int before = calls;

	assert(ulmk_pwm_enable(&dev, 0u, true) == ULMK_EINVAL);
	dev.class = ULMK_DEV_CLASS_PWM;
	assert(ulmk_pwm_config(&dev, 0u, 0u, 500u) == ULMK_EINVAL);
	assert(ulmk_pwm_set_duty(&dev, 0u, 1001u) == ULMK_EINVAL);
	assert(calls == before);
	assert(ulmk_pwm_config(&dev, 0u, 1000u, 0u) == ULMK_OK);
	check_enabled(0u, false);
	assert(ulmk_pwm_enable(&dev, 0u, true) == ULMK_OK);
	check_pwm(0u, ticks, 0u);
	assert(ulmk_pwm_set_duty(&dev, 0u, 1000u) == ULMK_OK);
	check_pwm(0u, ticks, 1000u);
	check_pwm(1u, ticks / 2u, 1000u);
}

static void test_pwm(void)
{
	ulmk_msg_t msg = { .label = PWM_MSG_CONFIG, .words = { 256u, 1u } };
#ifdef TEST_TC275
	uint32_t ticks = 6250u;
#else
	uint32_t ticks = 240000u;
#endif

	assert(!pwm_init(1u));
	fail_map = true;
	assert(!pwm_init(0u) && !g_pwm_ep);
	fail_map = false;
	assert(pwm_init(0u) == 42u && !pwm_init(0u));
	assert(ulmk_ep_call(g_pwm_ep, &msg) == ULMK_OK);
	assert((int32_t)msg.words[0] == ULMK_EINVAL);
	fail_pad = true;
	assert(pwm_config(0u, 1000u, 500u) == ULMK_EPERM);
	assert(pwm_enable(0u, 1) == ULMK_EINVAL);
	fail_pad = false;
	assert(pwm_config(0u, 1000u, 500u) == ULMK_OK);
	check_enabled(0u, false);
	assert(pwm_enable(0u, 1) == ULMK_OK);
	check_pwm(0u, ticks, 500u);
	assert(pwm_config(1u, 2000u, 1000u) == ULMK_OK);
	assert(pwm_enable(1u, 1) == ULMK_OK);
	check_pwm(1u, ticks / 2u, 1000u);
	check_pwm(0u, ticks, 500u);
	assert(pwm_set_duty(0u, 0u) == ULMK_OK);
	check_pwm(0u, ticks, 0u);
	assert(pwm_enable(0u, 0) == ULMK_OK);
	check_enabled(0u, false);
	check_enabled(1u, true);
	assert(pwm_set_duty(0u, 1000u) == ULMK_OK);
	check_pwm(0u, ticks, 0u);
	assert(pwm_enable(0u, 1) == ULMK_OK);
	check_enabled(0u, true);
	check_pwm(0u, ticks, 1000u);
#ifdef TEST_TC275
	assert(pwm_config(0u, 0u, 1001u) == ULMK_OK);
	assert(pwm_enable(0u, 1) == ULMK_OK);
	check_pwm(0u, ticks, 1000u);
	assert(pwm_config(0u, UINT32_MAX, 0u) == ULMK_OK);
	check_pwm(0u, 2u, 0u);
	assert(pwm_config(0u, 1u, 0u) == ULMK_OK);
	check_pwm(0u, 65535u, 0u);
#else
	assert(pwm_set_duty(0u, 1001u) == ULMK_EINVAL);
	assert(pwm_config(0u, 0u, 0u) == ULMK_EINVAL);
	assert(pwm_config(0u, UINT32_MAX, 0u) == ULMK_EINVAL);
	assert(pwm_config(0u, 120000000u, 1000u) == ULMK_OK);
	assert(pwm_enable(0u, 1) == ULMK_OK);
	check_pwm(0u, 2u, 1000u);
#endif
	test_pwm_class(ticks);
}

static void test_init(uint32_t hz)
{
	assert(!i2c_init(0u, 123456u));
	fail_syscall = ULMK_SYS_IRQ_BIND_HW;
	assert(!i2c_init(0u, hz) && !g_i2c_eps[0]);
	fail_syscall = ULMK_SYS_IRQ_ENABLE;
	assert(!i2c_init(0u, hz) && !g_i2c_eps[0]);
	fail_syscall = ULMK_SYS_THREAD_SPAWN;
	assert(!i2c_init(0u, hz) && !g_i2c_eps[0]);
	fail_syscall = 0u;
	fail_pad = true;
	assert(!i2c_init(0u, hz) && !g_i2c_eps[0]);
	fail_pad = false;
#ifndef TEST_TC275
	fail_rx = true;
	assert(!i2c_init(0u, hz) && closed == 1u);
	fail_rx = false;
#endif
	assert(i2c_init(0u, hz) == 42u && binds == 1u);
	assert(!i2c_init(0u, hz));
#ifndef TEST_TC275
	check_timing(hz ? hz : 400000u);
#endif
}

static void test_i2c_wire(void)
{
	ulmk_msg_t msg = { .label = 5u };
	unsigned int before = waits;

	assert(ulmk_ep_call(g_i2c_eps[0], &msg) == ULMK_OK);
	assert(!msg.words[0] && msg.words[2] == I2C_XFER_MAX && msg.words[3] == 1u);
	msg = (ulmk_msg_t){ .label = 2u, .words = { 0x38u, I2C_XFER_MAX + 1u } };
	assert(ulmk_ep_call(g_i2c_eps[0], &msg) == ULMK_OK);
	assert((int32_t)msg.words[0] == ULMK_EINVAL && waits == before);
	msg = (ulmk_msg_t){ .label = 2u, .words = { 0x38u, 5u } };
	assert(ulmk_ep_call(g_i2c_eps[0], &msg) == ULMK_OK);
	assert(!msg.label && !msg.words[0] && !msg.words[1]);
	assert(msg.words[2] == 0x5a5a5a5au && msg.words[3] == 0x5au);
}

static void test_i2c_class(void)
{
	ulmk_dev_t dev = {
		.ep = g_i2c_eps[0], .class = ULMK_DEV_CLASS_I2C, .flags = ULMK_DEV_F_PURE,
	};
	uint8_t tx[I2C_XFER_MAX] = { 1u };
	uint8_t rx[I2C_XFER_MAX] = {0};
	unsigned int before = calls;

	assert(ulmk_i2c_probe(&dev, 0xb8u) == ULMK_EINVAL);
	assert(calls == before);
	combined = true;
	assert(ulmk_i2c_write_read(&dev, 0x38u, tx, 1u, rx, 1u) == ULMK_OK);
	assert(calls == before + 1u && rx[0] == 0x5au);
#ifdef TEST_TC275
	assert(i2c.ADDRCFG.B.SOPE && IfxI2c_busIsFree(&i2c));
#endif
	rx[0] = 0x33u;
	fault_at = waits + 2u;
	fault = ARB;
	assert(ulmk_i2c_write_read(&dev, 0x38u, tx, 1u, rx, 1u) == ULMK_EPERM);
	assert(waits == fault_at && rx[0] == 0x33u);
	combined = false;
	assert(ulmk_i2c_probe(&dev, 0x38u) == ULMK_OK);
	assert(ulmk_i2c_write(&dev, 0x38u, tx, sizeof(tx)) == ULMK_OK);
	assert(ulmk_i2c_read(&dev, 0x38u, rx, sizeof(rx)) == ULMK_OK);
	assert(rx[0] == 0x5au && rx[sizeof(rx) - 1u] == 0x5au);
	timeout = true;
	rx[0] = 0x33u;
	assert(ulmk_i2c_read(&dev, 0x38u, rx, 1u) == ULMK_ETIMEOUT);
	assert(rx[0] == 0x33u);
	timeout = false;
}

static void test_i2c(void)
{
	uint8_t tx[16] = { 1u, 2u, 3u, 4u };
	uint8_t rx[17] = {0};
	ulmk_msg_t bad = { .label = I2C_MSG_WRITE, .words = { 0x38u, 257u } };

	assert(ulmk_ep_call(g_i2c_eps[0], &bad) == ULMK_OK);
	assert((int32_t)bad.words[0] == ULMK_EINVAL && !waits);
	assert(i2c_probe(0u, 0x38u) == ULMK_OK && waits == 1u);
	test_i2c_wire();
	test_i2c_class();
	fault_at = waits + 1u;
	fault = NO_ACK | DONE;
	assert(i2c_probe(0u, 0x38u) == ULMK_ESRCH);
	fault_at = waits + 2u;
	assert(i2c_writeread(0u, 0x38u, tx, 2u, rx, 1u) == ULMK_ESRCH);
	assert(waits == fault_at && !rx[0]);
	fault_at = waits + 1u;
	fault = ARB | NO_ACK | DONE;
	assert(i2c_write(0u, 0x38u, tx, 2u) == ULMK_EPERM);
	fault_at = waits + 2u;
	fault = ARB;
	assert(i2c_writeread(0u, 0x38u, tx, 2u, rx, 1u) == ULMK_EPERM);
	assert(waits == fault_at && !rx[0]);
	fault_at = waits + 1u;
	assert(i2c_read(0u, 0x38u, rx, 1u) == ULMK_EPERM && !rx[0]);
	timeout = true;
	assert(i2c_read(0u, 0x38u, rx, 1u) == ULMK_ETIMEOUT && !rx[0]);
	timeout = false;
	calls = 0u;
	assert(i2c_writeread(0u, 0x38u, tx, 4u, rx, I2C_XFER_MAX) == COUNT(I2C_XFER_MAX));
	assert(rx[0] == 0x5au && rx[I2C_XFER_MAX - 1u] == 0x5au && !rx[I2C_XFER_MAX]);
#ifdef TEST_TC275
	assert(calls == 2u);
	assert(i2c_write(0u, 0x38u, tx, 8u) == 8 && i2c.TPSCTRL.B.TPS == 9u);
	i2c.BUSSTAT.B.BS = IfxI2c_BusStatus_started;
	assert(i2c_probe(0u, 0x38u) == ULMK_EDEADLK && !i2c.ENDDCTRL.B.SETEND);
#else
	assert(calls == 1u);
	early_status = DONE;
	assert(i2c_write(0u, 0x38u, tx, 16u) == ULMK_OK && acks == waits + 1u);
	dma_result = ULMK_ETIMEOUT;
	assert(i2c_read(0u, 0x38u, rx, 1u) == ULMK_ETIMEOUT);
	early_status = NO_ACK | DONE;
	assert(i2c_read(0u, 0x38u, rx, 1u) == ULMK_ESRCH);
	early_status = 0u;
	dma_result = ULMK_OK;
	fault_at = waits + 1u;
	fault = 0u;
	assert(i2c_writeread(0u, 0x38u, tx, 1u, rx, 1u) == ULMK_ETIMEOUT);
	assert(waits == fault_at);
	assert(i2c_probe(0u, 0x38u) == ULMK_OK);
	i2c.ISR = I2C_ISR_BUSY;
	assert(i2c_probe(0u, 0x38u) == ULMK_EDEADLK);
#endif
	assert(i2c_write(0u, 0x38u, tx, I2C_XFER_MAX + 1u) == ULMK_EINVAL);
	assert(i2c_read(0u, 0x38u, rx, I2C_XFER_MAX + 1u) == ULMK_EINVAL);
}

int main(int argc, char **argv)
{
	(void)argv;
	test_pwm();
	test_init(argc > 1 ? 100000u : 0u);
	test_i2c();
	printf("PWM/I2C (%u bytes): PASS\n", I2C_XFER_MAX);
	return 0;
}
