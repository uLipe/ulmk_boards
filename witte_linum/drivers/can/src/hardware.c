/* SPDX-License-Identifier: MIT */
/* CubeH7 has no FDCAN LL. Use CMSIS fields without the HAL polling runtime. */
#include <string.h>
#include <gpio.h>
#include <pinmux.h>
#include "board_ll.h"
#include "_hardware.h"

#define RAM_STRIDE_WORDS	32u
#define RX_OFFSET_WORDS		8u
#define TX_OFFSET_WORDS		16u

struct can_hw {
	FDCAN_GlobalTypeDef *regs;
	volatile uint32_t *ram;
};

static struct can_hw controllers[CAN_MAX] __attribute__((section(".user_bss")));

static int configure_pads(uint8_t n)
{
	pinmux_cfg_t cfg = {
		.port = n ? 1u : 7u,
		.pin = n ? 12u : 13u,
		.dir = PINMUX_DIR_OUT,
		.alt = 9u,
	};
	uint16_t standby;
	int rc;

	standby = n ? GPIO_PIN(ULMK_BOARD_CAN_STD2_PORT, ULMK_BOARD_CAN_STD2_PIN) :
		      GPIO_PIN(ULMK_BOARD_CAN_STD1_PORT, ULMK_BOARD_CAN_STD1_PIN);
	rc = gpio_config(0u, standby, GPIO_DIR_OUT, GPIO_PULL_NONE);
	if (rc == ULMK_OK) {
		rc = gpio_set(0u, standby, 0);
	}
	if (rc == ULMK_OK) {
		rc = pinmux_config(0u, &cfg);
	}
	if (rc != ULMK_OK) {
		return rc;
	}
	cfg.pin++;
	cfg.dir = PINMUX_DIR_IN;
	cfg.pull = PINMUX_PULL_UP;
	return pinmux_config(0u, &cfg);
}

int can_hw_start(const struct can_bus *bus)
{
	struct can_hw *hw = &controllers[bus->index];
	uint32_t offset = bus->index * RAM_STRIDE_WORDS;
	uint32_t perms = ULMK_PERM_READ | ULMK_PERM_WRITE;
	FDCAN_GlobalTypeDef *regs;
	int rc;

	regs = ulmk_mem_map_resource(bus->index ? ULMK_RESOURCE_ID_FDCAN2 :
				     ULMK_RESOURCE_ID_FDCAN1, perms);
	hw->ram = ulmk_mem_map_resource(ULMK_RESOURCE_ID_CAN_RAM, perms);
	if (!regs || !hw->ram) {
		return ULMK_ENOMEM;
	}
	rc = configure_pads(bus->index);
	if (rc != ULMK_OK) {
		return rc;
	}
	hw->regs = regs;
	hw->ram += offset;
	regs->CCCR |= FDCAN_CCCR_INIT | FDCAN_CCCR_CCE;
	regs->NBTP = (29u << FDCAN_NBTP_NBRP_Pos) | (1u << FDCAN_NBTP_NTSEG1_Pos) |
		     (12u << FDCAN_NBTP_NTSEG2_Pos);
	regs->RXESC = 0u;
	regs->TXESC = 0u;
	regs->SIDFC = offset << 2;
	regs->XIDFC = 0u;
	regs->RXF0C = ((offset + RX_OFFSET_WORDS) << 2) | (1u << FDCAN_RXF0C_F0S_Pos);
	regs->TXBC = ((offset + TX_OFFSET_WORDS) << 2) | (1u << FDCAN_TXBC_NDTB_Pos);
	regs->GFC = 0u;
	regs->IR = FDCAN_IR_RF0N;
	regs->IE = FDCAN_IE_RF0NE;
	regs->ILE = FDCAN_ILE_EINT0;
	if (bus->loopback) {
		regs->CCCR |= FDCAN_CCCR_TEST;
		regs->TEST |= FDCAN_TEST_LBCK;
	}
	regs->CCCR &= ~(FDCAN_CCCR_INIT | FDCAN_CCCR_CCE);
	return ULMK_OK;
}

int can_hw_send(const struct can_bus *bus, const can_frame_t *frame)
{
	struct can_hw *hw = &controllers[bus->index];
	volatile uint32_t *tx = hw->ram + TX_OFFSET_WORDS;
	uint32_t payload[2];

	if (hw->regs->TXBRP & 1u) {
		return ULMK_ETIMEOUT;
	}
	memcpy(payload, frame->data, sizeof(payload));
	tx[0] = frame->id << 18;
	tx[1] = (uint32_t)frame->dlc << 16;
	tx[2] = payload[0];
	tx[3] = payload[1];
	__DMB();
	hw->regs->TXBAR = 1u;
	return ULMK_OK;
}

int can_hw_recv(const struct can_bus *bus, can_frame_t *frame)
{
	struct can_hw *hw = &controllers[bus->index];
	volatile uint32_t *rx = hw->ram + RX_OFFSET_WORDS;
	uint32_t payload[2];
	uint32_t bits;
	int rc;

	if (!(hw->regs->RXF0S & FDCAN_RXF0S_F0FL)) {
		rc = ulmk_irq_ack(bus->irq);
		if (rc != ULMK_OK) {
			return rc;
		}
		rc = ulmk_notif_wait(bus->rx, 1u, &bits);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	if (!(hw->regs->RXF0S & FDCAN_RXF0S_F0FL)) {
		return ULMK_ETIMEOUT;
	}
	frame->id = (rx[0] >> 18) & 0x7ffu;
	frame->dlc = (rx[1] >> 16) & 15u;
	payload[0] = rx[2];
	payload[1] = rx[3];
	memcpy(frame->data, payload, sizeof(payload));
	/* Each controller owns one element in FIFO 0. */
	hw->regs->RXF0A = 0u;
	hw->regs->IR = FDCAN_IR_RF0N;
	return ulmk_irq_ack(bus->irq);
}
