/* SPDX-License-Identifier: MIT */
#ifndef UL_TC275_MOCK_H
#define UL_TC275_MOCK_H

/* Compile the TC27D inlines and register definitions on the host. Replace
 * only the TriCore compiler intrinsics and the hardware CSR handshake. */
#include <stdint.h>
#include <ulmk/resources.h>
#define IFX_TYPESGCC_H_
#define IFXCPU_INTRINSICS_H
typedef int32_t fract;
typedef int16_t sfract;
#define __minu(a, b) ((a) < (b) ? (a) : (b))
#define __getbit(addr, n) ((*(addr) >> (n)) & 1u)
#include <Cpu/Std/Ifx_Types.h>
#include <Vadc/Std/IfxVadc.h>
#include <Asclin/Std/IfxAsclin.h>
#include <Port/Std/IfxPort.h>

extern Ifx_P fake_port;
extern int clock_stuck;
#undef ULMK_DT_P14_BASE
#define ULMK_DT_P14_BASE ((uintptr_t)&fake_port)
#define IfxAsclin_getClockStatus(asc) \
	(!clock_stuck && (asc)->CSR.B.CLKSEL != IfxAsclin_ClockSource_noClock)

#endif
