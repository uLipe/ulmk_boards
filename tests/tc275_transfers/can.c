/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <ulmk/microkernel.h>
#include <Multican/Std/IfxMultican.h>

static Ifx_CAN can;
static unsigned int waits;
static unsigned int acks;
static bool pending;
static bool keep_busy;

enum event {
	TX,
	RX,
	BOTH,
	STALE,
	RX_TIMEOUT,
};

static enum event events[3];

static uint32_t drain(ulmk_notif_t n, uint32_t mask)
{
	uint32_t bits = pending ? 1u : 0u;

	assert(n == 3u && mask == 1u && !can.MO[1].FCR.B.RXIE);
	assert(acks && !can.MO[0].CTR.B.SETTXRQ);
	pending = false;
	return bits;
}

static int wait_irq(ulmk_notif_t n, uint32_t mask, uint32_t *bits, uint32_t ms)
{
	enum event event;

	assert(n == 3u && mask == 1u && waits < 3u);
	if (ms) {
		assert(ms == 20u && !pending && can.MO[0].CTR.B.SETTXRQ);
		assert(!can.MO[1].FCR.B.RXIE && can.MO[0].FCR.B.TXIE);
	} else {
		assert(can.MO[1].FCR.B.RXIE);
	}
	event = events[waits++];
	can.MO[0].STAT.U = 0u;
	can.MO[0].STAT.B.TXRQ = ms != 0;
	if (event == RX || event == BOTH || event == RX_TIMEOUT) {
		can.MO[1].DATAL.U = 0x04030201u;
		can.MO[1].DATAH.U = 0xbebafecau;
		can.MO[1].STAT.B.NEWDAT = 1u;
		can.MO[1].STAT.B.RXPND = can.MO[1].FCR.B.RXIE;
	}
	if (event == RX_TIMEOUT) {
		return ULMK_ETIMEOUT;
	}
	if (event == TX || event == BOTH) {
		can.MO[0].STAT.B.TXRQ = 0u;
		can.MO[0].STAT.B.TXPND = 1u;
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
/* A failed transport requires killing the child; an error reply makes
 * the common server exit on its own.
 */
#define ulmk_ep_call_timeout(ep, msg, ms) \
	(assert((ms) == 100u), init_result ? ULMK_ETIMEOUT : test_call(ep, msg))
#define ulmk_sleep_ms sleep_ms
#define ulmk_notif_poll drain
#define ulmk_notif_wait_timeout wait_irq
#define ulmk_notif_wait(n, mask, bits) wait_irq(n, mask, bits, 0u)
#define ulmk_irq_ack ack
#define IfxMultican_MsgObj_getDataLengthCode consume_data
#include <drivers/can/src/hardware.c>
#include <drivers/can/src/server.c>
#include <can/server.c>

static struct can_bus inst = { .irq = 6u, .irq_notif = 3u, .bitrate = 500000u };
static struct can_filter filter;
static const can_frame_t frame = {
	.id = 0x321u,
	.dlc = 8u,
	.data = { 1, 2, 3, 4, 0xca, 0xfe, 0xba, 0xbe },
};

static void setup(bool loopback)
{
	memset((void *)&can, 0, sizeof(can));
	controllers[0].mcan = &can;
	inst.loopback = loopback;
	filter = (struct can_filter){0};
	waits = acks = 0u;
	pending = false;
	assert(hw_start(&controllers[0], &inst) == ULMK_OK);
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
	const ulmk_boot_info_t info = {0};
	struct ulmk_device_desc desc = { .config = 500000u | ULMK_CAN_LOOPBACK };
	struct ulmk_device_binding binding = {0};

	if (ulmk_start_can(&desc, &info, &binding) != ULMK_OK) {
		assert(!binding.ep && !binding.server);
		return ULMK_TID_INVALID;
	}
	assert(binding.ep == 2u && instances[0].loopback && instances[0].bitrate == 500000u);
	return binding.server;
}

static void check_filter(void)
{
	Ifx_CAN_MO *rx = controllers[0].rx;
	ulmk_msg_t msg = { .label = CAN_MSG_FILTER, .words = { 0x123u, 0x7f0u } };
	ulmk_msg_t reply = {0};

	dispatch(&inst, &filter, &msg, &reply);
	assert(can_status(&reply, NULL) == ULMK_OK);
	assert(IfxMultican_MsgObj_getMessageId(rx) == 0x123u);
	assert(rx->AMR.B.MIDE && rx->AMR.B.AM == 0x7f0u << 18);
	msg.words[1] = 0x800u;
	dispatch(&inst, &filter, &msg, &reply);
	assert(can_status(&reply, NULL) == ULMK_EINVAL);
	assert(rx->AMR.B.AM == 0x7f0u << 18);
	msg.label = CAN_MSG_SEND;
	msg.words[0] = 0x800u;
	msg.words[1] = 8u;
	dispatch(&inst, &filter, &msg, &reply);
	assert(can_status(&reply, NULL) == ULMK_EINVAL);
}

static void check_rx(void)
{
	can_frame_t rx;

	assert(receive_frame(&inst, &filter, &rx) == ULMK_OK);
	assert(rx.id == frame.id && rx.dlc == 8u);
	assert(!memcmp(rx.data, frame.data, 8u));
}

int main(void)
{
	expected_irq = 6u;
	expected_src = 0xf0038900u;
	expected_resources = ULMK_BOARD_RESOURCE(CAN);
	check_startup(init, g_can_eps);

	setup(true);
	assert(!controllers[0].rx->AMR.B.AM && controllers[0].rx->AMR.B.MIDE);
	check_filter();
	setup(false);
	can.N[0].SR.B.BOFF = 1u;
	assert(send_frame(&inst, &frame) == ULMK_ECANCELED && !waits);
	setup(false);
	events[0] = STALE;
	assert(send_frame(&inst, &frame) == ULMK_ECANCELED && waits == 1u);
	assert(can.MO[1].FCR.B.RXIE);
	setup(false);
	events[0] = TX;
	assert(send_frame(&inst, &frame) == ULMK_OK);
	assert(waits == 1 && acks == 2 && !can.MO[1].STAT.B.NEWDAT);
	assert(can.MO[0].DATAH.U == 0xbebafecau);
	events[1] = RX;
	check_rx();

	setup(true);
	events[0] = BOTH;
	assert(send_frame(&inst, &frame) == ULMK_OK);
	check_rx();
	assert(waits == 1 && acks == 2);

	setup(false);
	events[0] = RX_TIMEOUT;
	assert(send_frame(&inst, &frame) == ULMK_ETIMEOUT);
	assert(can.MO[1].FCR.B.RXIE);
	assert(send_frame(&inst, &frame) == ULMK_ETIMEOUT && waits == 1);
	check_rx();
	can.MO[0].STAT.U = 2u; /* previous TX completed after timeout */
	pending = true;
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
