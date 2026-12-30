/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ulmk/driver.h>
#include <ulmk/microkernel.h>
#include <pinmux.h>
#include <board_ll.h>
#include <dma/_protocol.h>
#include "drivers/qspi/src/qspi_internal.h"

#define ADC_DR	(ULMK_BOARD_ADC1_BASE + offsetof(ADC_TypeDef, DR))
#define TX_DR	(ULMK_BOARD_I2C3_BASE + offsetof(I2C_TypeDef, TXDR))
#define RX_DR	(ULMK_BOARD_I2C3_BASE + offsetof(I2C_TypeDef, RXDR))

static struct {
	DMA_TypeDef regs;
	DMA_Stream_TypeDef stream[3];
} controller;
static DMAMUX_Channel_TypeDef mux[3];
static QUADSPI_TypeDef qspi;
static uint32_t maps[ULMK_RESOURCE_LIMIT];
static uint32_t fail_map;
static uint32_t fail_bind;
static uint32_t fail_enable;
static uint32_t fail_spawn;
static uint32_t next_notif;
static uint32_t bound[32];
static uint32_t pending[32];
static uint32_t cache_clean;
static uint32_t cache_inv;
static bool fail_cache;
static uint32_t budget;
static uint32_t irq_waits;
static uint32_t qspi_aborts;
static uint32_t pads;
static uint32_t pad_fail;
static uint32_t pad_calls;
static uint32_t pops;
static bool arm_fails;
static bool early_tc;
static bool abort_fails;
static bool delayed_stop;
static enum { COMPLETE, TIMEOUT, ERROR_IRQ, SHORT_FIFO } outcome;

static const uint32_t dma_irqs[] = {
	ULMK_BOARD_IRQ_DMA_STR0, ULMK_BOARD_IRQ_DMA_STR1, ULMK_BOARD_IRQ_DMA_STR2,
};
static const uint32_t tc[] = { DMA_LISR_TCIF0, DMA_LISR_TCIF1, DMA_LISR_TCIF2 };
static const uint32_t te[] = { DMA_LISR_TEIF0, DMA_LISR_TEIF1, DMA_LISR_TEIF2 };

static void complete(uint32_t i, bool error)
{
	DMA_Stream_TypeDef *s = &controller.stream[i];
	uint8_t *buf = (uint8_t *)(uintptr_t)s->M0AR;
	uint32_t j;

	assert((s->CR & DMA_SxCR_EN) && (s->CR & DMA_SxCR_TCIE));
	assert((s->CR & DMA_SxCR_TEIE) && (s->CR & DMA_SxCR_DMEIE));
	assert(s->FCR & DMA_SxFCR_FEIE);
	assert(s->M0AR && !(s->M0AR % 32u));
	if (i != ULMK_BOARD_DMA_SLOT_I2C_TX) {
		for (j = 0u; j < (i ? s->NDTR : 2u); j++) {
			buf[j] = 0x80u + j;
		}
	}
	s->NDTR = 0u;
	s->CR &= ~DMA_SxCR_EN;
	controller.regs.LISR |= tc[i] | (error ? te[i] : 0u);
	pending[bound[dma_irqs[i]]] = 1u;
}

void test_barrier(void)
{
	controller.regs.LISR &= ~controller.regs.LIFCR;
	controller.regs.LIFCR = 0u;
	qspi.SR &= ~qspi.FCR;
	qspi.FCR = 0u;
	if (delayed_stop && controller.stream[1].NDTR) {
		controller.stream[1].CR |= DMA_SxCR_EN;
	}
	if (controller.stream[0].CR & DMA_SxCR_EN) {
		if (arm_fails) {
			controller.stream[0].CR &= ~DMA_SxCR_EN;
		} else if (early_tc) {
			complete(0u, false);
		}
	}
}

uint8_t test_pop(volatile void *address)
{
	assert(address == &qspi.DR && (qspi.SR & QUADSPI_SR_FLEVEL));
	qspi.SR -= 1u << QUADSPI_SR_FLEVEL_Pos;
	return 0xc0u + pops++;
}

int pinmux_config(uint8_t n, const pinmux_cfg_t *cfg)
{
	pad_calls++;
	assert(!n && cfg->pull == PINMUX_PULL_UP);
	assert(cfg->flags == PINMUX_F_VERY_HIGH_SPEED);
	if (cfg->port == 6u) {
		assert(cfg->pin == 6u && cfg->alt == 10u);
		pads |= 1u;
	} else {
		assert(cfg->port == 5u && cfg->pin >= 6u && cfg->pin <= 10u);
		assert(cfg->alt == ((cfg->pin == 8u || cfg->pin == 9u) ? 10u : 9u));
		pads |= 1u << (cfg->pin - 5u);
	}
	return pad_fail ? ULMK_EPERM : ULMK_OK;
}

static int qspi_irq(uint32_t ms)
{
	uint32_t len = (qspi.CCR & QUADSPI_CCR_DMODE) ? qspi.DLR + 1u : 0u;

	assert(qspi.CR & QUADSPI_CR_TCIE);
	assert(qspi.CR & QUADSPI_CR_TEIE);
	if (qspi.CR & QUADSPI_CR_ABORT) {
		assert(ms == 10u && (qspi.SR & QUADSPI_SR_BUSY));
		qspi_aborts++;
		if (abort_fails) {
			return ULMK_ETIMEOUT;
		}
		qspi.CR &= ~QUADSPI_CR_ABORT;
		qspi.SR = QUADSPI_SR_TCF;
		return ULMK_OK;
	}
	assert(ms == 100u && len <= 16u);
	pops = 0u;
	if (outcome == TIMEOUT) {
		qspi.SR = QUADSPI_SR_BUSY;
		return ULMK_ETIMEOUT;
	}
	if (outcome == SHORT_FIFO) {
		len--;
	}
	qspi.SR = QUADSPI_SR_TCF | (len << QUADSPI_SR_FLEVEL_Pos);
	if (outcome == ERROR_IRQ) {
		qspi.SR |= QUADSPI_SR_TEF;
	}
	return ULMK_OK;
}

static int wait_irq(uint32_t notif, uint32_t *bits, uint32_t ms)
{
	uint32_t i;

	assert(notif && ms);
	budget = ms;
	irq_waits++;
	*bits = 1u;
	if (notif == bound[ULMK_BOARD_IRQ_QSPI]) {
		assert(!pending[notif]);
		return qspi_irq(ms);
	}
	for (i = 0u; i < 3u; i++) {
		if (bound[dma_irqs[i]] != notif) {
			continue;
		}
		if (!pending[notif]) {
			if (outcome == TIMEOUT) {
				return ULMK_ETIMEOUT;
			}
			complete(i, outcome == ERROR_IRQ);
		}
		pending[notif] = 0u;
		return ULMK_OK;
	}
	abort();
}

static uint32_t map(uint32_t id)
{
	maps[id]++;
	if (fail_map == id) {
		return ULMK_ENOMEM;
	}
	switch (id) {
	case ULMK_RESOURCE_ID_DMA1:
		return (uintptr_t)&controller;
	case ULMK_RESOURCE_ID_DMAMUX1:
		return (uintptr_t)mux;
	case ULMK_RESOURCE_ID_QSPI:
		return (uintptr_t)&qspi;
	default:
		abort();
	}
}

/* Run the actual server entry through a single receive/reply rendezvous. */
static jmp_buf replied;
static ulmk_msg_t *request;
static ulmk_thread_attr_t threads[8];
static ulmk_ep_t ep_count;
static ulmk_ep_t active;
static ulmk_tid_t sender = 42u;

static uint32_t ipc(uint32_t nr, uintptr_t a, uintptr_t b, uintptr_t c)
{
	const ulmk_thread_attr_t *attr;

	switch (nr) {
	case ULMK_SYS_EP_CREATE:
		return ++ep_count;
	case ULMK_SYS_EP_DESTROY:
		assert(a == ep_count);
		ep_count--;
		return ULMK_OK;
	case ULMK_SYS_THREAD_SPAWN:
		attr = (const ulmk_thread_attr_t *)a;
		assert(attr->caps == (ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ));
		assert(attr->privilege == ULMK_PRIV_DRIVER);
		if (fail_spawn) {
			return ULMK_EPERM;
		}
		assert((uintptr_t)attr->arg == ep_count && ep_count < 8u);
		threads[ep_count] = *attr;
		return ep_count + 100u;
	case ULMK_SYS_EP_CALL:
		assert(!active && a && a <= ep_count);
		active = a;
		request = (ulmk_msg_t *)b;
		if (!setjmp(replied)) {
			threads[a].entry(threads[a].arg);
			abort();
		}
		active = 0u;
		return ULMK_OK;
	case ULMK_SYS_EP_RECV:
		assert(a == active);
		*(ulmk_msg_t *)b = *request;
		*(ulmk_tid_t *)c = sender;
		return ULMK_OK;
	case ULMK_SYS_EP_REPLY:
		assert(a == sender);
		*request = *(ulmk_msg_t *)b;
		longjmp(replied, 1);
	default:
		abort();
	}
}

uint32_t test_syscall(uint32_t nr, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{
	uint32_t bits;

	switch (nr) {
	case ULMK_SYS_MMAP:
		assert(active && !b && c == (ULMK_PERM_READ | ULMK_PERM_WRITE));
		assert(d == ULMK_MMAP_RESOURCE && a < ULMK_RESOURCE_LIMIT);
		assert(threads[active].resource_mask & (UINT64_C(1) << a));
		return map(a);
	case ULMK_SYS_NOTIF_CREATE:
		return ++next_notif;
	case ULMK_SYS_NOTIF_DESTROY:
		assert(a == next_notif);
		next_notif--;
		return ULMK_OK;
	case ULMK_SYS_IRQ_BIND_HW:
		assert(!bound[a] && b && !c && d);
		if (fail_bind == a) {
			return ULMK_ENOSPC;
		}
		bound[a] = b;
		return ULMK_OK;
	case ULMK_SYS_IRQ_ENABLE:
		assert(bound[a]);
		return fail_enable == a ? ULMK_EPERM : ULMK_OK;
	case ULMK_SYS_IRQ_ACK:
		assert(bound[a]);
		return ULMK_OK;
	case ULMK_SYS_NOTIF_POLL:
		assert(a && b == 1u);
		bits = pending[a];
		pending[a] = 0u;
		return bits;
	case ULMK_SYS_NOTIF_WAIT_TIMEOUT:
		assert(active && b == 1u);
		return wait_irq(a, (uint32_t *)c, d);
	case ULMK_SYS_DCACHE_CLEAN:
	case ULMK_SYS_DCACHE_INVALIDATE:
		assert(active == g_dma_ep && !(a % 32u) && b == 32u);
		if (nr == ULMK_SYS_DCACHE_CLEAN) {
			cache_clean++;
		} else {
			cache_inv++;
		}
		return fail_cache ? ULMK_EPERM : ULMK_OK;
	case ULMK_SYS_SLEEP:
		assert(active == g_qspi_ep && a == 2u);
		return ULMK_OK;
	default:
		return ipc(nr, a, b, c);
	}
}

int ulmk_start_base(const struct ulmk_device_desc *desc, const ulmk_boot_info_t *info,
		    struct ulmk_device_binding *out)
{
	(void)out;
	assert(!desc->path && info->resources);
	return ULMK_OK;
}

static void test_start(bool profile)
{
	static const ulmk_boot_resource_t resources[ULMK_RESOURCE_LIMIT];
	const ulmk_boot_info_t info = { .resources = resources, .resource_mask = UINT64_MAX };
	uint8_t data;

	fail_spawn = 1u;
	assert(!dma_init() && !qspi_init(0u) && !ep_count);
	fail_spawn = 0u;
	fail_map = ULMK_RESOURCE_ID_DMA1;
	assert(!dma_init() && !g_dma_ep);
	assert(dma_wait(0u, NULL, 0u, 3u) == ULMK_ESRCH);
	fail_map = ULMK_RESOURCE_ID_DMAMUX1;
	assert(!dma_init() && !g_dma_ep);
	fail_map = 0u;
	fail_bind = dma_irqs[1];
	assert(!dma_init() && !g_dma_ep && next_notif == 1u);
	fail_bind = 0u;
	fail_enable = dma_irqs[2];
	assert(!dma_init() && !g_dma_ep && next_notif == 3u);
	fail_enable = 0u;
	assert(dma_init() == 101u && dma_init() == 101u);
	assert(maps[ULMK_RESOURCE_ID_DMA1] == 2u && maps[ULMK_RESOURCE_ID_DMAMUX1] == 2u);
	assert(threads[1].resource_mask == ((UINT64_C(1) << ULMK_RESOURCE_ID_DMA1) |
					    (UINT64_C(1) << ULMK_RESOURCE_ID_DMAMUX1)));
	fail_map = ULMK_RESOURCE_ID_QSPI;
	assert(!qspi_init(0u) && !g_qspi_ep && !pads);
	assert(qspi_read(0u, 0u, &data, 1u) == ULMK_ESRCH);
	fail_map = 0u;
	pad_fail = 1u;
	assert(!qspi_init(0u) && !g_qspi_ep && !qspi.CR);
	pad_fail = 0u;
	fail_bind = ULMK_BOARD_IRQ_QSPI;
	assert(!qspi_init(0u) && !g_qspi_ep && next_notif == 3u);
	fail_bind = 0u;
	fail_enable = ULMK_BOARD_IRQ_QSPI;
	assert(!qspi_init(0u) && !g_qspi_ep && next_notif == 4u);
	fail_enable = 0u;
	if (profile) {
		assert(ulmk_device_manager_init(&info) == ULMK_OK);
	} else {
		assert(qspi_init(0u) == 102u);
	}
	assert(g_qspi_ep == 2u && !qspi_init(1u) && !qspi_init(0u) && ep_count == 2u);
	assert(maps[ULMK_RESOURCE_ID_QSPI] == 2u && pads == 0x3fu);
	assert(threads[2].resource_mask == UINT64_C(1) << ULMK_RESOURCE_ID_QSPI);
}

static void test_adc(void)
{
	uint8_t raw[2] = {0};
	uint32_t flags = DMA_FLAG_PSIZE_16 | DMA_FLAG_MSIZE_16;
	uint32_t inv;

	assert(dma_channel_open(0u, 9u, 0u) == ULMK_EINVAL);
	assert(dma_channel_open(0u, 9u, flags) == ULMK_OK);
	assert(dma_channel_open(0u, 9u, flags) == ULMK_ENOSPC);
	assert(dma_arm(0u, ADC_DR, NULL, 1u) == ULMK_EINVAL);
	assert(dma_arm(0u, TX_DR, NULL, 2u) == ULMK_EINVAL);
	arm_fails = true;
	assert(dma_arm(0u, ADC_DR, NULL, 2u) == ULMK_ECANCELED);
	assert(dma_wait(0u, raw, 2u, 100u) == ULMK_EINVAL);
	arm_fails = false;
	early_tc = true;
	inv = cache_inv;
	assert(dma_arm(0u, ADC_DR, NULL, 2u) == ULMK_OK);
	assert(!irq_waits && pending[bound[dma_irqs[0]]] && cache_inv == inv + 1u);
	assert(mux[0].CCR == LL_DMAMUX1_REQ_ADC1 && controller.stream[0].PAR == ADC_DR);
	assert(dma_channel_close(0u) == ULMK_EINVAL);
	assert(dma_arm(0u, ADC_DR, NULL, 2u) == ULMK_EINVAL);
	sender++;
	assert(dma_wait(0u, raw, 2u, 10u) == ULMK_EPERM);
	sender--;
	assert(dma_wait(0u, raw, 3u, 10u) == ULMK_EINVAL);
	assert(dma_wait(0u, raw, 2u, 100u) == ULMK_OK && budget == 100u);
	assert(raw[0] == 0x80 && raw[1] == 0x81 && cache_inv == inv + 2u);
	assert(dma_wait(0u, raw, 2u, 100u) == ULMK_EINVAL);
	early_tc = false;
	assert(dma_channel_close(0u) == ULMK_OK);
}

static void test_i2c_dma(void)
{
	uint8_t data[16] = { 1u, 2u, [12] = 0xfau, 0xfbu, 0xfcu, 0xfdu };
	uint32_t flags = DMA_FLAG_MINC | DMA_FLAG_DIR_M2P;
	ulmk_msg_t msg = { .label = DMA_MSG_OPEN, .words = { 257u, 74u, flags } };
	uint8_t rx[16] = { 0x55u };

	assert(!ulmk_ep_call(g_dma_ep, &msg) && (int32_t)msg.words[0] == ULMK_EINVAL);
	assert(dma_channel_open(1u, 73u, flags) == ULMK_EINVAL);
	assert(dma_channel_open(1u, 74u, flags) == ULMK_OK);
	assert(dma_channel_open(2u, 73u, DMA_FLAG_MINC) == ULMK_OK);
	assert(dma_arm(1u, TX_DR, NULL, 16u) == ULMK_EINVAL);
	assert(dma_arm(1u, TX_DR, data, 16u) == ULMK_OK && cache_clean == 1u);
	assert(!memcmp(data, (void *)(uintptr_t)controller.stream[1].M0AR, 16u));
	assert(mux[1].CCR == 74u && controller.stream[1].NDTR == 16u);
	assert(dma_arm(2u, RX_DR, NULL, 16u) == ULMK_OK && mux[2].CCR == 73u);
	complete(1u, false);
	complete(2u, true);
	assert(dma_wait(1u, NULL, 0u, 500u) == ULMK_OK && budget == 500u);
	assert(dma_wait(2u, rx, 16u, 23u) == ULMK_ECANCELED && rx[0] == 0x55u);
	outcome = TIMEOUT;
	assert(dma_xfer_read(2u, RX_DR, rx, 16u, 7u) == ULMK_ETIMEOUT && budget == 7u);
	assert(!(controller.stream[2].CR & DMA_SxCR_EN) && rx[0] == 0x55u);
	pending[bound[dma_irqs[2]]] = 1u;
	controller.regs.LISR |= DMA_LISR_TCIF2;
	assert(dma_xfer_read(2u, RX_DR, rx, 16u, 0u) == ULMK_ETIMEOUT);
	assert(budget == 1000u);
	outcome = COMPLETE;
	assert(dma_xfer_read(2u, RX_DR, rx, 16u, 9u) == ULMK_OK);
	assert(rx[0] == 0x80u && rx[15] == 0x8fu);
	assert(dma_xfer(1u, TX_DR, data, 13u, 6u) == ULMK_OK && budget == 6u);
}

static void test_delayed_stop(void)
{
	uint8_t data[2] = { 0xadu, 0x51u };
	uint8_t *buf;

	outcome = TIMEOUT;
	assert(dma_arm(1u, TX_DR, data, 2u) == ULMK_OK);
	delayed_stop = true;
	assert(dma_wait(1u, NULL, 0u, 5u) == ULMK_ETIMEOUT);
	data[0] = 0x11u;
	assert(dma_arm(1u, TX_DR, data, 2u) == ULMK_ECANCELED);
	buf = (uint8_t *)(uintptr_t)controller.stream[1].M0AR;
	assert(buf[0] == 0xadu);
	delayed_stop = false;
	complete(1u, false);
	outcome = COMPLETE;
	assert(dma_xfer(1u, TX_DR, data, 2u, 5u) == ULMK_OK);
	assert(buf[0] == 0x11u);
}

static void test_dma_errors(void)
{
	const uint8_t tx[] = { 0xadu, 0x51u };
	uint8_t data[2] = { 0x55u };
	ulmk_msg_t msg;

	dma_pack_load(&msg, 1u, 1u, tx, 1u);
	assert(!ulmk_ep_call(g_dma_ep, &msg) && dma_status(&msg) == ULMK_EINVAL);
	dma_pack_load(&msg, 1u, 0u, tx, 1u);
	assert(!ulmk_ep_call(g_dma_ep, &msg) && dma_status(&msg) == ULMK_OK);
	sender++;
	assert(dma_arm(1u, TX_DR, tx, 2u) == ULMK_EPERM);
	assert(dma_channel_close(1u) == ULMK_EPERM);
	sender--;
	fail_cache = true;
	assert(dma_arm(1u, TX_DR, tx, 2u) == ULMK_EPERM);
	assert(dma_arm(2u, RX_DR, NULL, 2u) == ULMK_EPERM);
	assert(!(controller.stream[1].CR & DMA_SxCR_EN));
	assert(!(controller.stream[2].CR & DMA_SxCR_EN));
	fail_cache = false;
	assert(dma_arm(2u, RX_DR, NULL, 2u) == ULMK_OK);
	fail_cache = true;
	assert(dma_wait(2u, data, 2u, 5u) == ULMK_EPERM && data[0] == 0x55u);
	fail_cache = false;
	assert(dma_xfer_read(2u, RX_DR, data, 2u, 5u) == ULMK_OK && data[1] == 0x81u);
}

static void test_custom(void)
{
	ulmk_dev_t flash;
	uint32_t args[5] = { 0 };
	uint32_t before = pad_calls;
	uint32_t waits = irq_waits;
	uint8_t data[16];
	int rc;

	assert(ulmk_device_open("/dev/qspi0", &flash) == ULMK_OK);
	assert(flash.ep == g_qspi_ep && flash.server == 102u && !flash.flags);
	assert(flash.class == ULMK_DEV_CLASS_NONE && !flash.instance);
	assert(ulmk_ioctl(&flash, 0x41ffu, args, 5u) == ULMK_ENOTSUP);
	assert(ulmk_read(&flash, data, 4u) == ULMK_ENOTSUP);
	args[0] = ULMK_BOARD_QSPI_FLASH_SIZE - 1u;
	args[1] = 2u;
	assert(ulmk_ioctl(&flash, QSPI_IOCTL_READ, args, 5u) == ULMK_EINVAL);
	assert(irq_waits == waits && pad_calls == before);
	assert(ulmk_ioctl(&flash, QSPI_IOCTL_JEDEC, args, 4u) == ULMK_OK);
	assert(!args[0] && args[1] == 0xc2c1c0u && (args[2] & QUADSPI_SR_TCF));
	assert(args[3] == qspi.CR && irq_waits == waits + 5u);
	args[0] = 0x123456u;
	args[1] = 16u;
	assert(ulmk_ioctl(&flash, QSPI_IOCTL_READ, args, 5u) == ULMK_OK);
	assert(qspi.AR == 0x123456u && args[1] == 0xc3c2c1c0u && args[4] == 0xcfcecdccu);
	args[0] = 5u;
	args[1] = 16u;
	assert(ulmk_ioctl(&flash, QSPI_IOCTL_CMD_READ, args, 5u) == ULMK_OK);
	assert((qspi.CCR & 0xffu) == 5u && args[4] == 0xcfcecdccu);
	args[0] = 5u;
	args[1] = 16u;
	rc = ulmk_ioctl(&flash, QSPI_IOCTL_CMD_READ_DBG, args, 5u);
	assert(rc == (int)(QUADSPI_SR_TCF | (16u << QUADSPI_SR_FLEVEL_Pos)));
	assert(args[0] == (uint32_t)rc && args[4] == 0xcfcecdccu);
	assert(qspi_cmd_read(0u, 5u, data, 16u) == ULMK_OK && data[15] == 0xcfu);
	outcome = ERROR_IRQ;
	assert(ulmk_ioctl(&flash, QSPI_IOCTL_JEDEC, args, 4u) == ULMK_ECANCELED);
	assert(!args[1] && (args[2] & QUADSPI_SR_TEF) && args[3] == qspi.CR);
	outcome = COMPLETE;
	assert(ulmk_device_close(&flash) == ULMK_OK);
	assert(!flash.ep && ep_count == 2u && pad_calls == before);
}

static void test_qspi(void)
{
	static const size_t sizes[] = { 12u, 13u, 16u };
	uint8_t data[17];
	uint32_t sr;
	size_t i;
	size_t j;
	ulmk_msg_t msg = { .label = QSPI_IOCTL_CMD_READ, .words = { 0x100u, 1u } };

	assert(!ulmk_ep_call(g_qspi_ep, &msg) && (int32_t)msg.words[0] == ULMK_EINVAL);
	assert(qspi_read(1u, 0u, data, 1u) == ULMK_EINVAL);
	assert(qspi_read(0u, UINT32_MAX, data, 1u) == ULMK_EINVAL);
	assert(qspi_read(0u, ULMK_BOARD_QSPI_FLASH_SIZE - 1u, data, 2u) == ULMK_EINVAL);
	assert(qspi_cmd_read(0u, 5u, data, 17u) == ULMK_EINVAL);
	for (i = 0u; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
		memset(data, 0, sizeof(data));
		assert(qspi_cmd_read_dbg(0u, 5u, data, sizes[i], &sr) == ULMK_OK);
		assert(qspi_last_cr() == qspi.CR && (sr & QUADSPI_SR_TCF));
		assert(data[sizes[i]] == 0u && pops == sizes[i]);
		for (j = 0u; j < sizes[i]; j++) {
			assert(data[j] == 0xc0u + j);
		}
	}
	assert(qspi_read(0u, 0x123456u, data, 16u) == ULMK_OK);
	assert(qspi.AR == 0x123456u && data[15] == 0xcfu);
	assert(qspi_cmd_read(0u, 0x9fu, data, 3u) == ULMK_OK);
	outcome = SHORT_FIFO;
	data[0] = 0x55u;
	assert(qspi_read(0u, 0u, data, 13u) == ULMK_ECANCELED && data[0] == 0x55u);
	outcome = ERROR_IRQ;
	assert(qspi_cmd_read_dbg(0u, 5u, data, 16u, &sr) == ULMK_ECANCELED);
	assert((sr & QUADSPI_SR_TEF) && data[0] == 0x55u && !qspi.SR);
	assert(qspi_last_cr() == qspi.CR);
	outcome = TIMEOUT;
	assert(qspi_cmd_read_dbg(0u, 5u, data, 12u, &sr) == ULMK_ETIMEOUT);
	assert(sr == QUADSPI_SR_BUSY && qspi_aborts == 1u && !qspi.SR);
	assert(qspi_last_cr() == qspi.CR);
	abort_fails = true;
	assert(qspi_read(0u, 0u, data, 3u) == ULMK_ETIMEOUT && qspi_aborts == 2u);
	assert(qspi.CR & QUADSPI_CR_ABORT);
	abort_fails = false;
	outcome = COMPLETE;
	pending[bound[ULMK_BOARD_IRQ_QSPI]] = 1u;
	assert(qspi_read(0u, 1u, data, 16u) == ULMK_OK && qspi_aborts == 3u);
	assert(data[15] == 0xcfu && !qspi.SR);
}

int main(int argc, char **argv)
{
	bool profile = argc == 2 && !strcmp(argv[1], "profile");

	test_start(profile);
	test_adc();
	test_i2c_dma();
	test_delayed_stop();
	test_dma_errors();
	if (profile) {
		test_custom();
	}
	test_qspi();
	puts("Linum DMA + QUADSPI: PASS");
	return 0;
}
