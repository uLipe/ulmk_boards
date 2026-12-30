/* SPDX-License-Identifier: MIT */
#include <ulmk/driver.h>
#include "board_services.h"

int ulmk_start_base(const struct ulmk_device_desc *desc,
		    const ulmk_boot_info_t *info, struct ulmk_device_binding *out)
{
	(void)desc;
	(void)out;
	return board_services_start(info);
}
