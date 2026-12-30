/* SPDX-License-Identifier: MIT */
#include <pinmux.h>
#include "board_config.h"
#include "I2c/Std/IfxI2c.h"
#include <i2c/_hardware.h>

#define PACKET_TIMEOUT_MS	5u
#define LOST			(1u << IFX_I2C_PIRQSS_AL_OFF)
#define NACK			(1u << IFX_I2C_PIRQSS_NACK_OFF)
#define END			(1u << IFX_I2C_PIRQSS_TX_END_OFF)

static int configure_pads(void)
{
	pinmux_cfg_t cfg = {
		.port = ULMK_BOARD_I2C0_SCL_PORT, .pin = ULMK_BOARD_I2C0_SCL_PIN,
		.alt = ULMK_BOARD_I2C0_SCL_ALT, .dir = PINMUX_DIR_OUT,
		.pull = PINMUX_PULL_NONE, .flags = PINMUX_F_OPENDRAIN,
	};
	int rc;

	rc = pinmux_config(0u, &cfg);
	if (rc != ULMK_OK) {
		return rc;
	}
	cfg.port = ULMK_BOARD_I2C0_SDA_PORT;
	cfg.pin = ULMK_BOARD_I2C0_SDA_PIN;
	cfg.alt = ULMK_BOARD_I2C0_SDA_ALT;
	return pinmux_config(0u, &cfg);
}

static void clear_events(Ifx_I2C *i2c)
{
	IfxI2c_clearAllProtocolInterruptSources(i2c);
	IfxI2c_clearAllErrorInterruptSources(i2c);
	IfxI2c_clearAllDtrInterruptSources(i2c);
}

int i2c_hw_init(struct i2c_bus *bus)
{
	Ifx_I2C *i2c;
	int rc;

	bus->controller = ulmk_mem_map((void *)(uintptr_t)ULMK_DT_I2C0_BASE,
				       ULMK_DT_I2C0_SIZE, ULMK_PERM_READ | ULMK_PERM_WRITE,
				       ULMK_MMAP_PERIPH);
	i2c = bus->controller;
	if (!i2c) {
		return ULMK_EPERM;
	}
	rc = configure_pads();
	if (rc != ULMK_OK) {
		return rc;
	}
	IfxI2c_stop(i2c);
	i2c->ADDRCFG.U = 0u;
	i2c->ADDRCFG.B.MnS = 1u;
	i2c->ADDRCFG.B.SONA = 1u;
	i2c->ADDRCFG.B.SOPE = 1u;
	/* Unlike the blocking iLLD master, TXD must not stall on a stuck SCL. */
	i2c->FIFOCFG.U = 0u;
	i2c->ERRIRQSM.U = 0u;
	clear_events(i2c);
	IfxI2c_enableProtocolInterruptSource(i2c,
		IfxI2c_ProtocolInterruptSource_arbitrationLost);
	IfxI2c_enableProtocolInterruptSource(i2c,
		IfxI2c_ProtocolInterruptSource_notAcknowledgeReceived);
	IfxI2c_enableProtocolInterruptSource(i2c,
		IfxI2c_ProtocolInterruptSource_transmissionEnd);
	IfxI2c_enableProtocolInterruptFlag(i2c);
	IfxI2c_run(i2c);
	return ULMK_OK;
}

static int wait_packet(struct i2c_bus *bus)
{
	Ifx_I2C *i2c = bus->controller;
	uint32_t bits;
	uint32_t status;
	int rc;

	/* A notification alone is not completion: ignore a late, stale wake. */
	status = i2c->PIRQSS.U;
	if (!(status & (LOST | NACK | END))) {
		rc = ulmk_notif_wait_timeout(bus->notif, 1u, &bits, PACKET_TIMEOUT_MS);
		if (rc != ULMK_OK) {
			return rc;
		}
		status = i2c->PIRQSS.U;
	}
	if (status & LOST) {
		return ULMK_EPERM;
	}
	if (status & NACK) {
		return ULMK_ESRCH;
	}
	if (!(status & END) || i2c->ERRIRQSS.U) {
		return ULMK_EPERM;
	}
	return ULMK_OK;
}

static void write_payload(Ifx_I2C *i2c, uint8_t addr, const uint8_t *data, uint8_t len)
{
	uint32_t packet = addr;
	uint8_t i;

	/* Address plus eight bytes fits in three words of the eight-word FIFO. */
	IfxI2c_setTransmitPacketSize(i2c, len + 1u);
	for (i = 1u; i <= len; i++) {
		if (!(i % 4u)) {
			IfxI2c_writeFifo(i2c, packet);
			IfxI2c_clearAllDtrInterruptSources(i2c);
			packet = 0u;
		}
		packet |= (uint32_t)data[i - 1u] << (8u * (i % 4u));
	}
	IfxI2c_writeFifo(i2c, packet);
	IfxI2c_clearAllDtrInterruptSources(i2c);
}

static int read_payload(Ifx_I2C *i2c, uint8_t *data, uint8_t len)
{
	uint32_t packet = 0u;
	uint8_t i;

	for (i = 0u; i < len; i++) {
		if (!(i % 4u)) {
			if (!i2c->FFSSTAT.B.FFS) {
				return ULMK_EPERM;
			}
			packet = i2c->RXD.U;
			IfxI2c_clearAllDtrInterruptSources(i2c);
		}
		data[i] = (uint8_t)(packet >> (8u * (i % 4u)));
	}
	return ULMK_OK;
}

static int finish_packet(struct i2c_bus *bus, int rc)
{
	Ifx_I2C *i2c = bus->controller;
	int ack;

	/* Never force SETEND after losing arbitration. */
	if (rc != ULMK_OK) {
		IfxI2c_stop(i2c);
		i2c->FIFOCFG.U = 0u;
		IfxI2c_run(i2c);
	}
	clear_events(i2c);
	ack = ulmk_irq_ack(bus->irq);
	(void)ulmk_notif_poll(bus->notif, 1u);
	return rc == ULMK_OK ? ack : rc;
}

int i2c_hw_phase(struct i2c_bus *bus, uint8_t addr7, uint8_t *data,
		 uint8_t len, bool read)
{
	Ifx_I2C *i2c = bus->controller;
	uint8_t addr = addr7 << 1;
	int rc;

	if (!IfxI2c_busIsFree(i2c)) {
		return ULMK_EDEADLK;
	}
	clear_events(i2c);
	IfxI2c_setTransmitPacketSize(i2c, 1u);
	if (read) {
		IfxI2c_setReceivePacketSize(i2c, len);
	}
	IfxI2c_writeFifo(i2c, addr | read);
	IfxI2c_clearAllDtrInterruptSources(i2c);
	rc = wait_packet(bus);
	if (rc == ULMK_OK && read) {
		rc = read_payload(i2c, data, len);
	}
	rc = finish_packet(bus, rc);
	if (rc != ULMK_OK || read || !len) {
		return rc;
	}
	/* The data packet re-addresses the slave and can itself lose arbitration. */
	if (!IfxI2c_busIsFree(i2c)) {
		return ULMK_EDEADLK;
	}
	write_payload(i2c, addr, data, len);
	return finish_packet(bus, wait_packet(bus));
}

static void set_auto_stop(Ifx_I2C *i2c, bool enable)
{
	/* ADDRCFG is only writable in configuration mode. */
	IfxI2c_stop(i2c);
	i2c->ADDRCFG.B.SOPE = enable;
	IfxI2c_run(i2c);
}

int i2c_hw_write_read(struct i2c_bus *bus, uint8_t addr7, uint8_t *data,
		      uint8_t wlen, uint8_t rlen)
{
	Ifx_I2C *i2c = bus->controller;
	uint8_t addr = addr7 << 1;
	int rc;

	if (!IfxI2c_busIsFree(i2c)) {
		return ULMK_EDEADLK;
	}
	/* SOPE=0 leaves the master in restart state after each TX_END. */
	set_auto_stop(i2c, false);
	clear_events(i2c);
	write_payload(i2c, addr, data, wlen);
	rc = finish_packet(bus, wait_packet(bus));
	if (rc == ULMK_OK && IfxI2c_getBusStatus(i2c) != IfxI2c_BusStatus_busyMaster) {
		rc = ULMK_EPERM;
	}
	if (rc == ULMK_OK) {
		IfxI2c_setReceivePacketSize(i2c, rlen);
		IfxI2c_setTransmitPacketSize(i2c, 1u);
		IfxI2c_writeFifo(i2c, addr | 1u);
		IfxI2c_clearAllDtrInterruptSources(i2c);
		rc = wait_packet(bus);
		if (rc == ULMK_OK) {
			rc = read_payload(i2c, data, rlen);
		}
		rc = finish_packet(bus, rc);
	}
	if (IfxI2c_getBusStatus(i2c) == IfxI2c_BusStatus_busyMaster) {
		int stop;

		i2c->ENDDCTRL.B.SETEND = 1u;
		stop = finish_packet(bus, wait_packet(bus));
		if (rc == ULMK_OK) {
			rc = stop;
		}
	}
	set_auto_stop(i2c, true);
	return rc;
}
