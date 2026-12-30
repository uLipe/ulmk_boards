/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <ulmk/microkernel.h>
#include <Multican/Std/IfxMultican.h>

static Ifx_CAN can;
static uint32_t ticks;
static unsigned int waits;
static unsigned int acks;
static bool during_ack;
static bool keep_busy;

enum event {
	TX,
	RX,
	BOTH,
	STALE,
	TIMEOUT,
};

static enum event events[3];

uint32_t board_timer_now_ticks(void)
{
	return ticks;
}

static int wait_irq(ulmk_notif_t n, uint32_t mask, uint32_t *bits, uint32_t ms)
{
	enum event event;

	assert(n == 3u && mask == 1u && waits < 3u);
	if (ms) {
		assert(ms == 20u - waits * 3u);
		if (!waits) {
			assert(can.MO[0].CTR.B.SETTXRQ);
		}
	}
	event = events[waits++];
	ticks += 300000u; /* 3 ms at 100 MHz */
	can.MO[0].STAT.U = 0u;
	can.MO[0].STAT.B.TXRQ = ms != 0;
	if (event == TIMEOUT) {
		return ULMK_ETIMEOUT;
	}
	if (event == TX || event == BOTH) {
		can.MO[0].STAT.B.TXRQ = 0u;
		can.MO[0].STAT.B.TXPND = 1u;
	}
	if (event == RX || event == BOTH) {
		can.MO[1].DATAL.U = 0x04030201u;
		can.MO[1].DATAH.U = 0xbebafecau;
		can.MO[1].STAT.B.NEWDAT = 1u;
		can.MO[1].STAT.B.RXPND = 1u;
	}
	*bits = 1u;
	return ULMK_OK;
}

/* In RAM, writes to CTR alias STAT. Apply the reset command as the
 * controller would, preserving NEWDAT across an interrupt acknowledge.
 */
static int ack(uint8_t srpn)
{
	assert(srpn == 6u);
	acks++;
	if (can.MO[1].CTR.B.RESRXPND) {
		assert(can.MO[1].CTR.U == 1u);
		can.MO[1].STAT.U = 8u;
	}
	if (can.MO[0].CTR.B.RESTXPND) {
		can.MO[0].STAT.U = 0u;
	}
	if (during_ack && acks == 1u) {
		can.MO[0].STAT.U = 2u;
	}
	return ULMK_OK;
}

static IfxMultican_DataLengthCode consume_data(Ifx_CAN_MO *rx)
{
	assert(rx->CTR.U == 8u);
	rx->STAT.U = 0u;
	return IfxMultican_MsgObj_getDataLengthCode(rx);
}

static int sleep_ms(uint32_t ms)
{
	assert(ms == 1u);
	can.PANCTR.B.BUSY = keep_busy;
	return ULMK_OK;
}

#include "_startup.h"
#define ulmk_sleep_ms sleep_ms
#define ulmk_notif_wait_timeout wait_irq
#define ulmk_notif_wait(n, mask, bits) wait_irq(n, mask, bits, 0u)
#define ulmk_irq_ack ack
#define IfxMultican_MsgObj_getDataLengthCode consume_data
#include <drivers/can/src/server.c>

static struct can_inst inst;
static const can_frame_t frame = {
	.id = 0x321u,
	.dlc = 8u,
	.data = { 1, 2, 3, 4, 0xca, 0xfe, 0xba, 0xbe },
};

static void setup(bool loopback)
{
	memset((void *)&can, 0, sizeof(can));
	inst.hw.mcan = &can;
	inst.irq_notif = 3u;
	inst.cfg.loopback = loopback;
	inst.cfg.rx_alti = 1u;
	ticks = UINT32_MAX - 100000u;
	waits = acks = 0u;
	during_ack = false;
	assert(hw_start(&inst.hw, &inst.cfg, 500000u) == ULMK_OK);
	assert(can.N[0].BTR.U == 0x3ec9u && can.N[0].PCR.B.RXSEL == 1u);
	assert(can.N[0].PCR.B.LBM == loopback && can.N[1].PCR.B.LBM == loopback);
	assert(can.PANCTR.B.PANAR2 == (loopback ? 2u : 1u));
	assert(can.MO[0].FCR.B.TXIE && !can.MO[0].IPR.B.TXINP);
	assert(can.MO[1].FCR.B.RXIE && !can.MO[1].IPR.B.RXINP);
	can.MO[0].STAT.U = 0u;
	can.MO[1].STAT.U = 0u;
}

static ulmk_tid_t init(void)
{
	return can_init(0u, 500000u, 1);
}

static void check_rx(void)
{
	can_frame_t rx;

	assert(receive_frame(&inst, &rx) == ULMK_OK);
	assert(rx.id == frame.id && rx.dlc == 8u);
	assert(!memcmp(rx.data, frame.data, 8u));
}

int main(void)
{
	expected_irq = 6u;
	expected_src = 0xf0038900u;
	expected_resources = (1u << 2) | (1u << 21);
	check_startup(init, g_can_eps);

	setup(false);
	events[0] = TX;
	assert(send_frame(&inst, &frame) == ULMK_OK);
	assert(waits == 1 && acks == 1 && !can.MO[1].STAT.B.NEWDAT);
	assert(can.MO[0].DATAH.U == 0xbebafecau);
	events[1] = RX;
	check_rx();

	setup(true);
	events[0] = BOTH;
	assert(send_frame(&inst, &frame) == ULMK_OK);
	check_rx();
	assert(waits == 1 && acks == 1);

	setup(true);
	events[0] = RX;
	events[1] = TX;
	assert(send_frame(&inst, &frame) == ULMK_OK);
	check_rx();
	assert(waits == 2 && acks == 2);

	setup(true);
	during_ack = true;
	assert(send_frame(&inst, &frame) == ULMK_OK);
	assert(waits == 1 && acks == 2);
	check_rx();

	setup(false);
	events[0] = RX;
	events[1] = TIMEOUT;
	assert(send_frame(&inst, &frame) == ULMK_ETIMEOUT);
	assert(send_frame(&inst, &frame) == ULMK_ETIMEOUT && waits == 2);
	check_rx();
	can.MO[0].STAT.U = 2u; /* previous TX completed after timeout */
	waits = 0u;
	events[0] = STALE;
	events[1] = TX;
	assert(send_frame(&inst, &frame) == ULMK_OK && waits == 2);

	can.PANCTR.B.BUSY = 1u;
	keep_busy = true;
	assert(panel_ready(&can) == ULMK_ETIMEOUT);
	keep_busy = false;
	assert(panel_ready(&can) == ULMK_OK);
	puts("MultiCAN TX/RX: PASS");
	return 0;
}
