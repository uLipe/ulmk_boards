/* SPDX-License-Identifier: MIT */
#include <Cpu/Std/Ifx_Types.h>

/* Single host thread, no other writer of the RAM-backed TGC registers. */
#define Ifx__ldmst(address, mask, value) \
	(*(address) = (*(address) & ~(mask)) | ((value) & (mask)))
