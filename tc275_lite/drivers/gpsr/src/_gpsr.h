/* SPDX-License-Identifier: MIT */
#ifndef UL_GPSR_INTERNAL_H
#define UL_GPSR_INTERNAL_H

#include <gpsr.h>

#define GPSR_INSTANCES	1u
#define GPSR_OPEN	1u
#define GPSR_KICK	2u
#define GPSR_CLOSE	3u

extern ulmk_ep_t gpsr_eps[GPSR_INSTANCES];

#endif
