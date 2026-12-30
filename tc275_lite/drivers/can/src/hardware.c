/* SPDX-License-Identifier: MIT */
/*
 * MultiCAN uses Node0 TX + Node1 RX in internal loopback: a single node
 * does not self-ACK (LEC=3 / TXRQ stuck). External traffic uses Node0
 * and the TLE9251. board_init selects fCAN = fSPB under EndInit.
 */
#include <string.h>
#include <can.h>
#include <can/_hardware.h>
#include <pinmux.h>
#include "_tc27d.h"

static struct can_hw controllers[CAN_MAX] __attribute__((section(".user_bss")));

int can_hw_start(const struct can_bus *bus)
{
	struct can_hw *hw = &controllers[bus->index];
	int rc;

	rc = map_controller(hw);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = pinmux_can();
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = hw_start(hw, bus);
	return rc == ULMK_OK ? ulmk_irq_enable(bus->irq) : rc;
}

int can_hw_set_filter(const struct can_bus *bus, uint32_t id, uint32_t mask)
{
	Ifx_CAN_MO *rx = controllers[bus->index].rx;

	/* Invalidate the mailbox while changing ID and mask as a pair. */
	mo_clr(rx, IfxMultican_MsgObjStatusFlag_messageValid);
	mo_clr(rx, IfxMultican_MsgObjStatusFlag_newData);
	mo_clr(rx, IfxMultican_MsgObjStatusFlag_receivePending);
	IfxMultican_MsgObj_setMessageId(rx, id, FALSE);
	IfxMultican_MsgObj_setAcceptanceMask(rx, mask, FALSE);
	IfxMultican_MsgObj_setMatchingId(rx, TRUE);
	mo_set(rx, IfxMultican_MsgObjStatusFlag_messageValid);
	return ULMK_OK;
}

uint32_t can_hw_diag(const struct can_bus *bus)
{
	return hw_diag(&controllers[bus->index]);
}

/* INT0 is shared. Clear interrupt causes, not RX data: the receive MO
 * retains NEWDAT until RECV. An expired SEND may also complete during RECV.
 */
int can_hw_service_irq(const struct can_bus *bus, bool *sent)
{
	const struct can_hw *hw = &controllers[bus->index];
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
	return ulmk_irq_ack(bus->irq);
}

int can_hw_prepare_tx(const struct can_bus *bus, const can_frame_t *frame)
{
	const struct can_hw *hw = &controllers[bus->index];
	Ifx_CAN_MO *tx = hw->tx;
	uint32_t payload[2];

	if (IfxMultican_Node_getPointer(hw->mcan, IfxMultican_NodeId_0)->SR.B.BOFF) {
		return ULMK_ECANCELED;
	}
	/* A timeout ends the wait, not ownership by the controller. */
	if (tx->STAT.B.TXRQ) {
		return ULMK_ETIMEOUT;
	}
	memcpy(payload, frame->data, sizeof(payload));
	mo_clr(tx, IfxMultican_MsgObjStatusFlag_transmitPending);
	mo_clr(tx, IfxMultican_MsgObjStatusFlag_messageValid);
	tx->DATAL.U = payload[0];
	tx->DATAH.U = payload[1];
	IfxMultican_MsgObj_setMessageId(tx, frame->id, FALSE);
	IfxMultican_MsgObj_setDataLengthCode(tx, (IfxMultican_DataLengthCode)frame->dlc);
	mo_set(tx, IfxMultican_MsgObjStatusFlag_newData);
	mo_set(tx, IfxMultican_MsgObjStatusFlag_messageValid);
	return ULMK_OK;
}

void can_hw_rx_interrupt(const struct can_bus *bus, bool enable)
{
	IfxMultican_MsgObj_setReceiveInterrupt(controllers[bus->index].rx, enable);
}

void can_hw_request_tx(const struct can_bus *bus)
{
	mo_set(controllers[bus->index].tx, IfxMultican_MsgObjStatusFlag_transmitRequest);
}

int can_hw_recv(const struct can_bus *bus, can_frame_t *frame)
{
	const struct can_hw *hw = &controllers[bus->index];
	uint32_t bits;
	int rc;

	while (!hw->rx->STAT.B.NEWDAT) {
		rc = ulmk_notif_wait(bus->irq_notif, 1u, &bits);
		if (rc != ULMK_OK) {
			return rc;
		}
		rc = can_hw_service_irq(bus, NULL);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	if (hw->rx->STAT.B.RXPND) {
		rc = can_hw_service_irq(bus, NULL);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	return hw_rx_frame(hw, frame);
}
