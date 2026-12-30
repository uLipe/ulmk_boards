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
#define CAN_TX_TIMEOUT_MS	20u
#define CAN_IRQ_EVENTS		(FDCAN_IR_RF0N | FDCAN_IR_TC | FDCAN_IR_BO)
#define FILTER_CLASSIC		(2u << 30)
#define FILTER_FIFO0		(1u << 27)

struct can_hw {
	FDCAN_GlobalTypeDef *regs;
	volatile uint32_t *ram;
};

static struct can_hw controllers[CAN_MAX] __attribute__((section(".user_bss")));

static int configure_pads(uint8_t n)
{
	pinmux_cfg_t cfg = {
		.port = n ? 1u : 7u,
		.pin = 13u,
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
	cfg.pin = n ? 12u : 14u;
	cfg.dir = PINMUX_DIR_IN;
	cfg.pull = PINMUX_PULL_UP;
	return pinmux_config(0u, &cfg);
}

void can_hw_set_filter(const struct can_bus *bus, uint32_t id, uint32_t mask)
{
	struct can_hw *hw = &controllers[bus->index];

	/* One aligned standard filter element: SFT, SFEC, SFID1, SFID2. */
	hw->ram[0] = FILTER_CLASSIC | FILTER_FIFO0 | (id << 16) | mask;
	__DMB();
}

static int set_init(FDCAN_GlobalTypeDef *regs, uint32_t init)
{
	int rc;

	regs->CCCR = (regs->CCCR & ~FDCAN_CCCR_INIT) | init;
	if ((regs->CCCR & FDCAN_CCCR_INIT) == init) {
		return ULMK_OK;
	}
	rc = ulmk_sleep_ms(1u);
	if (rc != ULMK_OK) {
		return rc;
	}
	return (regs->CCCR & FDCAN_CCCR_INIT) == init ? ULMK_OK : ULMK_ETIMEOUT;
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
	rc = set_init(regs, FDCAN_CCCR_INIT);
	if (rc != ULMK_OK) {
		return rc;
	}
	regs->CCCR |= FDCAN_CCCR_CCE;
	/* PLL1Q / 30 / (1 + 12 + 3) = 500 kbit/s, sample at 81.25%. */
	regs->NBTP = (29u << FDCAN_NBTP_NBRP_Pos) | (11u << FDCAN_NBTP_NTSEG1_Pos) |
		     (2u << FDCAN_NBTP_NTSEG2_Pos);
	regs->RXESC = 0u;
	regs->TXESC = 0u;
	can_hw_set_filter(bus, 0u, 0u);
	regs->SIDFC = (offset << 2) | (1u << FDCAN_SIDFC_LSS_Pos);
	regs->XIDFC = 0u;
	regs->RXF0C = ((offset + RX_OFFSET_WORDS) << 2) | (1u << FDCAN_RXF0C_F0S_Pos);
	regs->TXBC = ((offset + TX_OFFSET_WORDS) << 2) | (1u << FDCAN_TXBC_NDTB_Pos);
	regs->GFC = FDCAN_GFC_RRFE | FDCAN_GFC_RRFS |
		    (2u << FDCAN_GFC_ANFE_Pos) | (2u << FDCAN_GFC_ANFS_Pos);
	regs->IR = CAN_IRQ_EVENTS;
	regs->TXBTIE = 1u;
	regs->IE = FDCAN_IE_RF0NE | FDCAN_IE_TCE | FDCAN_IE_BOE;
	regs->ILS = 0u;
	regs->ILE = FDCAN_ILE_EINT0;
	if (bus->loopback) {
		regs->CCCR |= FDCAN_CCCR_TEST | FDCAN_CCCR_MON;
		regs->TEST |= FDCAN_TEST_LBCK;
	} else {
		regs->CCCR &= ~(FDCAN_CCCR_TEST | FDCAN_CCCR_MON);
	}
	return set_init(regs, 0u);
}

/* IT0 is shared. Clearing RF0N does not release the FIFO element. */
static int service_irq(const struct can_bus *bus, FDCAN_GlobalTypeDef *regs, bool *sent)
{
	uint32_t events = regs->IR & CAN_IRQ_EVENTS;
	int rc;

	if (sent) {
		*sent = (events & FDCAN_IR_TC) && (regs->TXBTO & 1u) && !(regs->TXBRP & 1u);
	}
	regs->IR = events;
	rc = ulmk_irq_ack(bus->irq);
	if (rc != ULMK_OK) {
		return rc;
	}
	return (regs->PSR & FDCAN_PSR_BO) ? ULMK_ECANCELED : ULMK_OK;
}

static int transmit(const struct can_bus *bus, FDCAN_GlobalTypeDef *regs)
{
	uint32_t bits;
	bool sent;
	int rc;

	/* TXBAR resets TXBTO, not an earlier TC or its notification. */
	rc = service_irq(bus, regs, NULL);
	if (rc != ULMK_OK) {
		return rc;
	}
	(void)ulmk_notif_poll(bus->irq_notif, 1u);
	__DMB();
	regs->TXBAR = 1u;
	rc = ulmk_notif_wait_timeout(bus->irq_notif, 1u, &bits, CAN_TX_TIMEOUT_MS);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = service_irq(bus, regs, &sent);
	if (rc != ULMK_OK) {
		return rc;
	}
	return sent ? ULMK_OK : ULMK_ECANCELED;
}

int can_hw_send(const struct can_bus *bus, const can_frame_t *frame)
{
	struct can_hw *hw = &controllers[bus->index];
	volatile uint32_t *tx = hw->ram + TX_OFFSET_WORDS;
	uint32_t payload[2];
	int rc;

	if (hw->regs->PSR & FDCAN_PSR_BO) {
		return ULMK_ECANCELED;
	}
	if (hw->regs->TXBRP & 1u) {
		return ULMK_ETIMEOUT;
	}
	memcpy(payload, frame->data, sizeof(payload));
	tx[0] = frame->id << 18;
	tx[1] = (uint32_t)frame->dlc << 16;
	tx[2] = payload[0];
	tx[3] = payload[1];
	/* FIFO 0 keeps receiving while only TX and bus-off can wake IT0. */
	hw->regs->IE &= ~FDCAN_IE_RF0NE;
	rc = transmit(bus, hw->regs);
	hw->regs->IE |= FDCAN_IE_RF0NE;
	return rc;
}

static int receive_one(const struct can_bus *bus, struct can_hw *hw, can_frame_t *frame)
{
	volatile uint32_t *rx = hw->ram + RX_OFFSET_WORDS;
	uint32_t payload[2];
	uint32_t bits;
	int rc;

	while (!(hw->regs->RXF0S & FDCAN_RXF0S_F0FL)) {
		if (hw->regs->PSR & FDCAN_PSR_BO) {
			return ULMK_ECANCELED;
		}
		rc = ulmk_notif_wait(bus->irq_notif, 1u, &bits);
		if (rc != ULMK_OK) {
			return rc;
		}
		rc = service_irq(bus, hw->regs, NULL);
		if (rc != ULMK_OK) {
			return rc;
		}
	}
	frame->id = (rx[0] >> 18) & 0x7ffu;
	frame->dlc = (rx[1] >> 16) & 15u;
	if (frame->dlc > sizeof(frame->data)) {
		frame->dlc = sizeof(frame->data);
	}
	payload[0] = rx[2];
	payload[1] = rx[3];
	memcpy(frame->data, payload, sizeof(payload));
	/* Each controller owns one element in FIFO 0. */
	hw->regs->RXF0A = 0u;
	return service_irq(bus, hw->regs, NULL);
}

int can_hw_recv(const struct can_bus *bus, can_frame_t *frame)
{
	struct can_hw *hw = &controllers[bus->index];
	uint32_t filter = hw->ram[0];
	int rc;

	/* A FIFO element may have arrived under the previous filter. */
	do {
		rc = receive_one(bus, hw, frame);
	} while (rc == ULMK_OK && ((frame->id ^ (filter >> 16)) & filter & 0x7ffu));
	return rc;
}
