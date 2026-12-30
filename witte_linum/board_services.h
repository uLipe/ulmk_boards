/* SPDX-License-Identifier: MIT */
#ifndef BOARD_SERVICES_H
#define BOARD_SERVICES_H

#include <ulmk/microkernel.h>
#include "board_cache.h"

/* Start once from root. The void wrapper exits on a partial startup. */
int board_services_start(const ulmk_boot_info_t *info);
void board_services_init(const ulmk_boot_info_t *info);

/* Root-only alternative to board_services_init; no LEDs or unused panel devices. */
#define BOARD_PANEL_DISPLAY	(1u << 0)
#define BOARD_PANEL_TOUCH	(1u << 1)

int board_panel_init(const ulmk_boot_info_t *info, uint32_t services);

#endif /* BOARD_SERVICES_H */
