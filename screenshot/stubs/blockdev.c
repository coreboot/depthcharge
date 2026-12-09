// SPDX-License-Identifier: GPL-2.0

#include "drivers/storage/blockdev.h"

int get_all_bdevs(blockdev_type_t type, struct list_node **bdevs)
{
	static struct list_node empty_list;

	if (bdevs)
		*bdevs = &empty_list;
	return 0;
}
