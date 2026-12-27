/* SPDX-License-Identifier: MIT */
/*
 * drivers/common/illd_port.h — pinmux server's PORT inventory.
 */
#ifndef ILLD_PORT_H
#define ILLD_PORT_H

#include <stdint.h>
#include <ulmk/microkernel.h>
#include "board_config.h"
#include "Port/Std/IfxPort.h"

#define ILLD_PORTS(X)							\
	X(0u, P00) X(2u, P02) X(10u, P10) X(11u, P11) X(12u, P12)	\
	X(13u, P13) X(14u, P14) X(15u, P15) X(20u, P20) X(21u, P21)	\
	X(22u, P22) X(23u, P23) X(32u, P32) X(33u, P33) X(34u, P34)

#define ILLD_PORT_BIT(n, name)	| ULMK_BOARD_RESOURCE(name)
#define ILLD_PORT_MASK		(UINT64_C(0) ILLD_PORTS(ILLD_PORT_BIT))

static inline Ifx_P *illd_port_map(uint8_t port, uint64_t *mapped)
{
	uintptr_t base;
	size_t size;
	uint64_t bit;

#define PORT_CASE(n, name)					\
	case n:							\
		base = ULMK_DT_##name##_BASE;			\
		size = ULMK_DT_##name##_SIZE;			\
		bit = ULMK_BOARD_RESOURCE(name);		\
		break;
	switch (port) {
	ILLD_PORTS(PORT_CASE)
	default:
		return NULL;
	}
#undef PORT_CASE

	if (!(*mapped & bit)) {
		if (!ulmk_mem_map((void *)base, size,
				  ULMK_PERM_READ | ULMK_PERM_WRITE,
				  ULMK_MMAP_PERIPH)) {
			return NULL;
		}
		*mapped |= bit;
	}
	return (Ifx_P *)base;
}

/*
 * IfxPort_setPinMode() lives in IfxPort.c and pulls EndInit/mfcr paths.
 * For digital ports the IOCR write needs no EndInit — mirror that path here
 * using the iLLD SFR type.
 */
static inline void illd_port_set_mode(Ifx_P *port, uint8_t pin,
				      IfxPort_Mode mode)
{
	volatile Ifx_P_IOCR0 *iocr = &port->IOCR0;
	uint8_t iocr_index = (uint8_t)(pin / 4u);
	uint8_t shift = (uint8_t)((pin & 3u) * 8u);
	uint32_t mask = 0xFFu << shift;
	uint32_t val = ((uint32_t)mode) << shift;

	iocr[iocr_index].U = (iocr[iocr_index].U & ~mask) | val;
}

#endif /* ILLD_PORT_H */
