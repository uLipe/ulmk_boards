/* SPDX-License-Identifier: MIT */
#ifndef UL_CAN_TC27D_H
#define UL_CAN_TC27D_H

#include "IfxCan_reg.h"
#include "Multican/Std/IfxMultican.h"

#define CAN_MO_TX		0u
#define CAN_MO_RX		1u
#define CAN_BTR_500K		0x3EC9u

struct can_board_cfg {
	uint8_t tx_port;
	uint8_t tx_pin;
	uint8_t tx_alt;
	uint8_t rx_port;
	uint8_t rx_pin;
	uint8_t rx_alti;
	uint8_t nen_port;
	uint8_t nen_pin;
	uint8_t loopback;
};

struct can_hw {
	Ifx_CAN *mcan;
	Ifx_CAN_MO *tx;
	Ifx_CAN_MO *rx;
};

/* CTR is write-only. The Std flag helpers require the non-inline
 * IfxMultican.c unit (including privileged clock and watchdog code).
 */
static void mo_clr(Ifx_CAN_MO *mo, IfxMultican_MsgObjStatusFlag flag)
{
	mo->CTR.U = 1u << (uint32_t)flag;
}

static void mo_set(Ifx_CAN_MO *mo, IfxMultican_MsgObjStatusFlag flag)
{
	mo->CTR.U = 1u << ((uint32_t)flag + 16u);
}

/* PANCTR has no ready IRQ. At setup only, allow one scheduler sleep
 * instead of the unbounded spin in IfxMultican_waitListReady().
 */
static int panel_ready(Ifx_CAN *mcan)
{
	int rc;

	if (!mcan->PANCTR.B.BUSY) {
		return ULMK_OK;
	}
	rc = ulmk_sleep_ms(1u);
	if (rc != ULMK_OK) {
		return rc;
	}
	return mcan->PANCTR.B.BUSY ? ULMK_ETIMEOUT : ULMK_OK;
}

static int pin_nen_low(uint8_t port, uint8_t pin)
{
	pinmux_cfg_t cfg;
	int rc;

	if (port == 0xFFu) {
		return ULMK_OK;
	}
	cfg.port  = port;
	cfg.pin   = pin;
	cfg.dir   = PINMUX_DIR_OUT;
	cfg.pull  = PINMUX_PULL_NONE;
	cfg.alt   = PINMUX_ALT_GPIO;
	cfg.flags = 0u;
	rc = pinmux_config(0u, &cfg);
	if (rc != ULMK_OK) {
		return rc;
	}
	return pinmux_set((uint16_t)((port << 8) | pin), 0);
}

static int pinmux_can(const struct can_board_cfg *cfg)
{
	pinmux_cfg_t pm;
	int rc;

	pm.port  = cfg->tx_port;
	pm.pin   = cfg->tx_pin;
	pm.dir   = PINMUX_DIR_OUT;
	pm.pull  = PINMUX_PULL_NONE;
	pm.alt   = cfg->tx_alt;
	pm.flags = 0u;
	rc = pinmux_config(0u, &pm);
	if (rc != ULMK_OK) {
		return rc;
	}

	pm.port  = cfg->rx_port;
	pm.pin   = cfg->rx_pin;
	pm.dir   = PINMUX_DIR_IN;
	pm.pull  = PINMUX_PULL_UP;
	pm.alt   = PINMUX_ALT_GPIO;
	rc = pinmux_config(0u, &pm);
	if (rc != ULMK_OK) {
		return rc;
	}

	return pin_nen_low(cfg->nen_port, cfg->nen_pin);
}

static uint32_t bitrate_to_btr(uint32_t bitrate)
{
	if (bitrate == 250000u) {
		return 0x3ED3u;
	}
	if (bitrate == 125000u) {
		return 0x3EE7u;
	}
	return CAN_BTR_500K;
}

/*
 * Leave INIT+CCE set until message objects are allocated.  Starting the
 * node before MO setup is what produced ACK errors / lost NEWDAT on HIL.
 */
static void node_prepare(Ifx_CAN_N *node, uint32_t btr, int loopback,
			 uint8_t rxsel)
{
	IfxMultican_Node_resetControlRegister(node);
	IfxMultican_Node_resetInterruptPointers(node);
	IfxMultican_Node_resetErrorCounters(node);
	node->PCR.U = 0u;
	node->PCR.B.RXSEL = rxsel;
	IfxMultican_Node_setLoopBackMode(node, loopback != 0);
	node->BTR.U = btr;
}

static void node_start(Ifx_CAN_N *node)
{
	IfxMultican_Node_disableConfigurationChange(node);
	IfxMultican_Node_activate(node);
}

static int mo_init(Ifx_CAN *mcan, uint8_t index, uint8_t list)
{
	Ifx_CAN_MO *mo = IfxMultican_MsgObj_getPointer(mcan, index);
	Ifx_CAN_PANCTR cmd = { .U = 0u };
	Ifx_CAN_MO_CTR ctr = { .U = 0u };
	int rc;

	mo->CTR.U = 0x0000FFFFu;
	cmd.B.PANCMD = 2u; /* append to node list */
	cmd.B.PANAR1 = index;
	cmd.B.PANAR2 = list;
	mcan->PANCTR.U = cmd.U;
	rc = panel_ready(mcan);
	if (rc != ULMK_OK) {
		return rc;
	}

	mo->FCR.U = 0u;
	mo->IPR.U = 0u;
	mo->AR.U = 0u;
	mo->AMR.U = 0x3FFFFFFFu;
	IfxMultican_MsgObj_setDataLengthCode(mo, IfxMultican_DataLengthCode_8);
	IfxMultican_MsgObj_clearFifoGatewayPointers(mo);
	IfxMultican_MsgObj_setMessagePendingNumber(mo, index);
	IfxMultican_MsgObj_clearDataRegisters(mo);
	IfxMultican_MsgObj_setPriorityClass(mo, IfxMultican_Priority_ListOrder);
	IfxMultican_MsgObj_setMessageId(mo, 0x321u, FALSE);
	ctr.B.SETMSGVAL = 1u;
	if (index == CAN_MO_TX) {
		IfxMultican_MsgObj_setTransmitInterruptNodePointer(mo, IfxMultican_SrcId_0);
		IfxMultican_MsgObj_setTransmitInterrupt(mo, TRUE);
		ctr.B.SETTXEN0 = 1u;
		ctr.B.SETTXEN1 = 1u;
		ctr.B.SETDIR = 1u;
	} else {
#ifdef ULMK_USERSPACE_DRIVERS
		/* Until a client sets a filter, accept any standard identifier. */
		IfxMultican_MsgObj_setAcceptanceMask(mo, 0u, FALSE);
#endif
		IfxMultican_MsgObj_setReceiveInterruptNodePointer(mo, IfxMultican_SrcId_0);
		IfxMultican_MsgObj_setReceiveInterrupt(mo, TRUE);
		ctr.B.SETRXEN = 1u;
	}
	mo->CTR.U = ctr.U;
	return ULMK_OK;
}

static int hw_start(struct can_hw *hw, const struct can_board_cfg *cfg,
		    uint32_t bitrate)
{
	Ifx_CAN *mcan = hw->mcan;
	Ifx_CAN_N *node_tx;
	Ifx_CAN_N *node_rx;
	uint32_t btr;
	uint32_t i;
	int rc;

	rc = panel_ready(mcan);
	if (rc != ULMK_OK) {
		return rc;
	}
	for (i = 0u; i < 8u; i++) {
		IfxMultican_clearPendingMessageNotification(mcan, (uint16)i);
	}
	IfxMultican_clearMessagePendingSeletor(mcan);
	IfxMultican_setMessageIndexMask(mcan, 0xFFFFFFFFu);

	btr = bitrate_to_btr(bitrate);
	node_tx = IfxMultican_Node_getPointer(mcan, IfxMultican_NodeId_0);
	node_rx = IfxMultican_Node_getPointer(mcan, IfxMultican_NodeId_1);
	node_prepare(node_tx, btr, cfg->loopback, cfg->rx_alti);
	if (cfg->loopback) {
		node_prepare(node_rx, btr, 1, 0u);
	}

	hw->tx = IfxMultican_MsgObj_getPointer(mcan, CAN_MO_TX);
	hw->rx = IfxMultican_MsgObj_getPointer(mcan, CAN_MO_RX);
	rc = mo_init(mcan, CAN_MO_TX, 1u);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = mo_init(mcan, CAN_MO_RX, cfg->loopback ? 2u : 1u);
	if (rc != ULMK_OK) {
		return rc;
	}

	node_start(node_tx);
	if (cfg->loopback) {
		node_start(node_rx);
	}
	return ULMK_OK;
}

static uint32_t hw_diag(const struct can_hw *hw)
{
	Ifx_CAN_N *n0;
	Ifx_CAN_N *n1;
	uint32_t d = 0u;

	n0 = IfxMultican_Node_getPointer(hw->mcan, IfxMultican_NodeId_0);
	n1 = IfxMultican_Node_getPointer(hw->mcan, IfxMultican_NodeId_1);
	d |= (uint32_t)hw->mcan->MCR.B.CLKSEL & 0xFu;
	d |= ((uint32_t)n0->PCR.B.LBM & 1u) << 4;
	d |= ((uint32_t)n1->PCR.B.LBM & 1u) << 5;
	d |= ((uint32_t)n0->CR.B.INIT & 1u) << 6;
	d |= ((uint32_t)n1->CR.B.INIT & 1u) << 7;
	d |= ((uint32_t)hw->tx->STAT.B.TXRQ & 1u) << 8;
	d |= ((uint32_t)hw->tx->STAT.B.MSGVAL & 1u) << 9;
	d |= ((uint32_t)hw->tx->STAT.B.LIST & 0xFu) << 10;
	d |= ((uint32_t)hw->rx->STAT.B.NEWDAT & 1u) << 14;
	d |= ((uint32_t)hw->rx->STAT.B.RXEN & 1u) << 15;
	d |= ((uint32_t)hw->rx->STAT.B.LIST & 0xFu) << 16;
	d |= ((uint32_t)n0->SR.B.TXOK & 1u) << 20;
	d |= ((uint32_t)n0->SR.B.RXOK & 1u) << 21;
	d |= ((uint32_t)n1->SR.B.RXOK & 1u) << 22;
	d |= ((uint32_t)n0->SR.B.LEC & 0x7u) << 23;
	d |= ((uint32_t)n1->SR.B.LEC & 0x7u) << 26;
	d |= ((uint32_t)hw->mcan->CLC.B.DISS & 1u) << 29;
	return d;
}

/* INT0 is shared. Clear interrupt causes, not RX data: the receive MO
 * retains NEWDAT until RECV. An expired SEND may also complete during RECV.
 */
static int service_irq(const struct can_hw *hw, bool *sent)
{
	Ifx_CAN_MO_STAT status = hw->tx->STAT;

	if (status.B.TXPND) {
		mo_clr(hw->tx, IfxMultican_MsgObjStatusFlag_transmitPending);
	}
	if (hw->rx->STAT.B.RXPND) {
		mo_clr(hw->rx, IfxMultican_MsgObjStatusFlag_receivePending);
	}
	if (sent) {
		*sent = status.B.TXPND && !status.B.TXRQ;
	}
	return ulmk_irq_ack(CAN_SRPN);
}

static int prepare_tx(const struct can_hw *hw, const can_frame_t *f)
{
	Ifx_CAN_MO *tx = hw->tx;

	if (IfxMultican_Node_getPointer(hw->mcan, IfxMultican_NodeId_0)->SR.B.BOFF) {
		return ULMK_ECANCELED;
	}
	/* A timeout ends the wait, not ownership by the controller. */
	if (tx->STAT.B.TXRQ) {
		return ULMK_ETIMEOUT;
	}
	mo_clr(tx, IfxMultican_MsgObjStatusFlag_transmitPending);
	mo_clr(tx, IfxMultican_MsgObjStatusFlag_messageValid);
	tx->DATAL.U = can_pack_word(f->data);
	tx->DATAH.U = can_pack_word(f->data + 4);
	IfxMultican_MsgObj_setMessageId(tx, f->id, FALSE);
	IfxMultican_MsgObj_setDataLengthCode(tx,
		(IfxMultican_DataLengthCode)f->dlc);
	mo_set(tx, IfxMultican_MsgObjStatusFlag_newData);
	mo_set(tx, IfxMultican_MsgObjStatusFlag_messageValid);
	return ULMK_OK;
}

/* Suppress only the INT0 request. The RX object keeps accepting frames. */
static void rx_interrupt(const struct can_hw *hw, bool enable)
{
	IfxMultican_MsgObj_setReceiveInterrupt(hw->rx, enable);
}

static void request_tx(const struct can_hw *hw)
{
	mo_set(hw->tx, IfxMultican_MsgObjStatusFlag_transmitRequest);
}

static bool rx_available(const struct can_hw *hw)
{
	return hw->rx->STAT.B.NEWDAT;
}

static bool rx_pending(const struct can_hw *hw)
{
	return hw->rx->STAT.B.RXPND;
}

#ifdef ULMK_USERSPACE_DRIVERS
static void hw_set_filter(const struct can_hw *hw, uint32_t id, uint32_t mask)
{
	Ifx_CAN_MO *rx = hw->rx;

	/* Invalidate the mailbox while changing ID and mask as a pair. */
	mo_clr(rx, IfxMultican_MsgObjStatusFlag_messageValid);
	mo_clr(rx, IfxMultican_MsgObjStatusFlag_newData);
	mo_clr(rx, IfxMultican_MsgObjStatusFlag_receivePending);
	IfxMultican_MsgObj_setMessageId(rx, id, FALSE);
	IfxMultican_MsgObj_setAcceptanceMask(rx, mask, FALSE);
	IfxMultican_MsgObj_setMatchingId(rx, TRUE);
	mo_set(rx, IfxMultican_MsgObjStatusFlag_messageValid);
}
#endif

static int hw_rx_frame(const struct can_hw *hw, can_frame_t *f)
{
	Ifx_CAN_MO *rx = hw->rx;
	Ifx_CAN_MO_STAT status;
	uint32_t lo;
	uint32_t hi;

	/* As in IfxMultican_MsgObj_readMessage, detect an overwrite while
	 * copying. Leave a newer frame available for the next RECV.
	 */
	mo_clr(rx, IfxMultican_MsgObjStatusFlag_newData);
	lo = rx->DATAL.U;
	hi = rx->DATAH.U;
	f->id = IfxMultican_MsgObj_getMessageId(rx);
	f->dlc = (uint8_t)IfxMultican_MsgObj_getDataLengthCode(rx);
	status = rx->STAT;
	if (status.B.RXUPD || status.B.NEWDAT) {
		return ULMK_ECANCELED;
	}
	if (f->dlc > sizeof(f->data)) {
		f->dlc = sizeof(f->data);
	}
	can_unpack_word(lo, f->data);
	can_unpack_word(hi, f->data + 4);
	return ULMK_OK;
}

static int map_controller(struct can_hw *hw)
{
	hw->mcan = ulmk_mem_map((void *)(uintptr_t)ULMK_DT_CAN_BASE,
				     ULMK_DT_CAN_SIZE,
				     ULMK_PERM_READ | ULMK_PERM_WRITE,
				     ULMK_MMAP_PERIPH);
	if ((uintptr_t)hw->mcan != ULMK_DT_CAN_BASE) {
		return ULMK_EPERM;
	}
	return ULMK_OK;
}

#endif
