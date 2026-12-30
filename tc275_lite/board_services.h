/* SPDX-License-Identifier: MIT */
#ifndef BOARD_SERVICES_H
#define BOARD_SERVICES_H

#include <ulmk/microkernel.h>

/*
 * Call one entry point once from root. Startup can leave running servers
 * on failure: do not retry or launch dependent clients. The legacy void
 * entry exits the root on failure; board_services_start returns the error.
 * HIL failure codes: 70 pinmux, 71 STM0, 72 ASCLIN0, 73 GPIO, 74 LEDs (hex).
 * The "console" profile starts pinmux and serial without the tick.
 * "base" depends on it and starts the timer, GPIO and LEDs.
 */
int board_services_start(const ulmk_boot_info_t *info);
void board_services_init(const ulmk_boot_info_t *info);

#endif /* BOARD_SERVICES_H */
