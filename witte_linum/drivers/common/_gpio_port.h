/* SPDX-License-Identifier: MIT */
#ifndef UL_GPIO_PORT_H
#define UL_GPIO_PORT_H

#include <stdint.h>
#include <ulmk/microkernel.h>
#include "board_config.h"
#include "board_ll.h"

#define GPIO_PORT_COUNT (ULMK_DT_GPIO_SIZE / ULMK_BOARD_GPIO_STRIDE)

/* Pad configuration and digital I/O have separate address spaces. The full
 * A..K window is not a single exact PMSAv7 region; map only the ports used.
 */
struct gpio_ports {
	GPIO_TypeDef *mapped[GPIO_PORT_COUNT];
};

static inline GPIO_TypeDef *gpio_port(struct gpio_ports *ports, uint8_t port)
{
	uintptr_t base;

	if (port >= GPIO_PORT_COUNT) {
		return NULL;
	}
	if (!ports->mapped[port]) {
		base = ULMK_DT_GPIO_BASE + port * ULMK_BOARD_GPIO_STRIDE;
		ports->mapped[port] = ulmk_mem_map((void *)base, ULMK_BOARD_GPIO_STRIDE,
						   ULMK_PERM_READ | ULMK_PERM_WRITE,
						   ULMK_MMAP_PERIPH);
	}
	return ports->mapped[port];
}

#endif
