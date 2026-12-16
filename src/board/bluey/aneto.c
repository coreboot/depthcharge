/*
 * This file is part of the coreboot project.
 *
 * Copyright (C) 2026, The Linux Foundation.  All rights reserved.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#include <libpayload.h>
#include "base/fw_config.h"
#include "base/init_funcs.h"
#include "drivers/input/mkbp/keymatrix.h"
#include "drivers/soc/x1p42100.h"
#include "variant.h"

#define NVME_PCI_DEV PCI_DEV(0x1, 0, 0)

pcidev_t variant_get_nvme_pcidev()
{
	return NVME_PCI_DEV;
}

uintptr_t variant_get_ec_spi_base()
{
	return QUP_SERIAL13_BASE;
}

uintptr_t variant_get_gsc_i2c_base()
{
	return QUP_SERIAL10_BASE;
}

bool variant_nvme_supported(void)
{
	if (fw_config_probe(FW_CONFIG(STORAGE_TYPE, STORAGE_TYPE_UNKNOWN)) ||
	    fw_config_probe(FW_CONFIG(STORAGE_TYPE, STORAGE_TYPE_NVME)))
		return true;

	return false;
}

bool variant_ufs_supported(void)
{
	if (fw_config_probe(FW_CONFIG(STORAGE_TYPE, STORAGE_TYPE_UNKNOWN)) ||
	    fw_config_probe(FW_CONFIG(STORAGE_TYPE, STORAGE_TYPE_UFS)))
		return true;

	return false;
}

static int aneto_keymatrix_fixup(void)
{
	if (mkbp_keymatrix.rows > 4 && mkbp_keymatrix.cols > 12) {
		/*
		 * Horus 2.1 places Delete (0x006f) at (row 2, col 12) instead
		 * of the standard v4.0 location at (row 4, col 11).
		 */
		mkbp_keymatrix.scancodes[2][12] = 0x006f;
		mkbp_keymatrix.scancodes[4][11] = 0xffff;
	}

	return 0;
}

INIT_FUNC(aneto_keymatrix_fixup);
