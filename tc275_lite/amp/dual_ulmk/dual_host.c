/* SPDX-License-Identifier: MIT */
#include <board_console.h>
#include "_gate.h"

_Static_assert(STREAM_OFFSET == DUAL_QUEUE_BYTES && GATE_DEPTH == 4u,
	       "CPU2 virtqueue profile mismatch");
_Static_assert(ULMK_BOARD_STM1_BASE == 0xf0000100u &&
	       ULMK_BOARD_SRC_STM1_SR0 == 0xf0038498u, "STM1 reservation mismatch");

int dual_wait(ulmk_notif_t events, uint32_t timeout)
{
	uint32_t bits;
	int rc;

	rc = ulmk_notif_wait_timeout(events, 1, &bits, timeout);
	if (rc != ULMK_OK || bits != 1) {
		board_console_printf("DUAL: wait=%d stage=%x sleeps=%u calls=%u ICR=%x\n",
				     rc, GATE_TRACE, DUAL_PROGRESS->sleeps,
				     DUAL_PROGRESS->calls, STM2_ICR);
		return rc == ULMK_ETIMEOUT ? AMP_TIMEOUT : AMP_IO;
	}
	STM2_ICR = 0;
	STM2_ISCR = DUAL_CMP1_CLEAR;
	__asm__ volatile("dsync" ::: "memory");
	return ulmk_irq_ack(GATE_IRQ) == ULMK_OK ? AMP_OK : AMP_IO;
}

int dual_boot_wait(ulmk_notif_t events)
{
	int rc;

	DUAL_HOST_ARMED = 1;
	__asm__ volatile("dsync" ::: "memory");
	rc = dual_wait(events, 3000);
	if (rc != AMP_OK) {
		return rc;
	}
	board_console_printf("DUAL: CPU2 stage=%x sleeps=%u elapsed=%u hz=%u\n",
			     GATE_TRACE, DUAL_PROGRESS->sleeps, DUAL_PROGRESS->elapsed,
			     ULMK_BOARD_FSTM_HZ);
	if (GATE_TRACE != DUAL_READY || DUAL_PROGRESS->sleeps != 2 ||
	    DUAL_PROGRESS->elapsed < 190000000u || DUAL_PROGRESS->elapsed > 250000000u ||
	    DUAL_PROGRESS->calls) {
		return AMP_PROTOCOL;
	}
	return AMP_OK;
}

int dual_check_ipc(uint32_t expected)
{
	board_console_printf("DUAL: CPU2 service=0 local IPC calls=%u expected=%u\n",
			     DUAL_PROGRESS->calls, expected);
	return GATE_TRACE == DUAL_READY && DUAL_PROGRESS->calls == expected ?
		AMP_OK : AMP_PROTOCOL;
}
