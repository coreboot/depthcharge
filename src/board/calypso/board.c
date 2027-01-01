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

#include <assert.h>
#include <libpayload.h>
#include "base/cleanup_funcs.h"
#include "base/fw_config.h"
#include "base/init_funcs.h"
#include "base/late_init_funcs.h"
#include "boot/commandline.h"
#include "boot/fit.h"
#include "drivers/bus/i2c/qcom_qupv3_i2c.h"
#include "drivers/bus/usb/usb.h"
#include "drivers/bus/spi/qcom_qspi.h"
#include "drivers/bus/spi/qcom_qupv3_spi.h"
#include "drivers/ec/cros/spi.h"
#include "drivers/flash/spi.h"
#include "drivers/gpio/gpio.h"
#include "drivers/gpio/qcom_gpio.h"
#include "drivers/gpio/sysinfo.h"
#include "drivers/power/chromeec.h"
#include "drivers/power/psci.h"
#include "drivers/soc/qcom_spmi.h"
#include "drivers/soc/qcom_spmi_defs.h"
#include "drivers/soc/calypso.h"
#include "drivers/sound/gpio_amp.h"
#include "drivers/sound/route.h"
#include "drivers/sound/wsa8845_sndw.h"
#include "drivers/storage/blockdev.h"
#include "drivers/storage/nvme.h"
#include "drivers/storage/qcom_ufs.h"
#include "drivers/tpm/google/i2c.h"
#include <lp_vboot.h>
#include <pci.h>
#include <pci/pci.h>
#include "variant.h"
#include <vb2_api.h>
#include "vboot/util/flag.h"

#define BEEP_DURATION_MS		120
#define WSA8845_DEVICE_INDEX	1

static const VpdDeviceTreeMap vpd_dt_map[] = {
	{ "bluetooth_mac0", "bluetooth0/local-bd-address" },
	{ "wifi_mac0", "wifi0/local-mac-address" },
	{}
};

#define MDP_INTF_TIMING_ENGINE_ADDR 0x0AE3A000
#define EDP_SW_RESET_ADDR 0xAF6C010
#define DISP_CC_CORE_GDSCR_ADDR 0xAF09000

/*
 * In Qualcomm platforms (such as Snapdragon X Elite):
 * Secondary PMICs (e.g., PMC8380, PM8550 where sid > 0):
 *    The GPIO peripheral block begins at 0x8800.
 * Primary PMK PMIC (e.g., PMK8550 / PMK8850 at sid == 0):
 *     The GPIO peripheral block is mapped starting at 0xB800 (0x8800 + 0x3000).
 *
 * (In fact, this exact 0x8800 vs 0xB800 offset discrepancy on PMK8550 was a known
 *  issue in the Linux kernel device tree (pmk8550.dtsi), where pmk8550_gpios had
 *  to be corrected from 0x8800 to 0xB800).
 */

#define SPMI_ADDR(sid, reg) (((sid) << 16) | (reg))

#define PMIC_GPIO_BASE_OFFSET(sid) ((sid) == 0 ? 0xB800 : 0x8800)

#define PMIC_GPIO_BASE(sid, gpio_num) \
    (PMIC_GPIO_BASE_OFFSET(sid) + (((gpio_num) - 1) * 0x100))

#define PMIC_GPIO_REG(sid, gpio_num, reg) \
    (SPMI_ADDR((sid), PMIC_GPIO_BASE((sid), (gpio_num))) + (reg))

#define PMIC_GPIO_DIG_OUT_SOURCE_CTL 0x44

#define BACKLIGHT_PWM_PMIC_SID   0x00
#define BACKLIGHT_PWM_PMIC_GPIO  5

#define BACKLIGHT_PWM_DIG_OUT_SOURCE_CTL \
    PMIC_GPIO_REG(BACKLIGHT_PWM_PMIC_SID, BACKLIGHT_PWM_PMIC_GPIO, PMIC_GPIO_DIG_OUT_SOURCE_CTL)

#define GPIO_OUTPUT_HIGH 0x80
#define GPIO_OUTPUT_LOW 0x00

#define GPIO_PANEL_BACKLIGHT_EN GPIO(18)
#define GPIO_PANEL_POWER_ON GPIO(70)

__weak bool variant_support_seamless_display(void)
{
	return true;
}

__weak void variant_display_teardown(void)
{
	/* Disable panel power */
	gpio_set(&new_gpio_output(GPIO_PANEL_POWER_ON)->ops, 0);

	/* Disable panel backlight */
	gpio_set(&new_gpio_output(GPIO_PANEL_BACKLIGHT_EN)->ops, 0);

	return;
}

/* TODO: Remove it once SMMU issue is fixed */
static int display_teardown(struct CleanupFunc *cleanup, CleanupType type)
{
	/* Avoid display teardown if seamless display is supported */
	if (variant_support_seamless_display())
		return 0;

	QcomSpmi *pmic_spmi = new_qcom_spmi(PMIC_CORE_REGISTERS_ADDR,
			    PMIC_REG_CHAN0_ADDR,
			    PMIC_REG_LAST_CHAN_ADDR - PMIC_REG_FIRST_CHAN_ADDR);

	uint8_t value = pmic_spmi->read8(pmic_spmi, BACKLIGHT_PWM_DIG_OUT_SOURCE_CTL);

	if (value == GPIO_OUTPUT_HIGH) {
		printf("Tearing down the display\n");

		/* Call the variant's display power-down logic */
		variant_display_teardown();

		/* Disable backlight */
		pmic_spmi->write8(pmic_spmi, BACKLIGHT_PWM_DIG_OUT_SOURCE_CTL, GPIO_OUTPUT_LOW);

		/* Disable TE */
		write32p(MDP_INTF_TIMING_ENGINE_ADDR, 0x0);

		/* wait for a vsync pulse */
		mdelay(20);

		/* Reset eDP */
		write32p(EDP_SW_RESET_ADDR, 0x1);
		mdelay(20);
		write32p(EDP_SW_RESET_ADDR, 0x0);

		/* Disable DPU GDSC */
		write32p(DISP_CC_CORE_GDSCR_ADDR, 0x222f801);
	}
	free(pmic_spmi);
	return 0;
}

static void usb_setup(void)
{
	UsbHostController *usb_host;

	usb_host = new_usb_hc(XHCI, QCOM_XHCI_TYPE_A_BASE);
	list_insert_after(&usb_host->list_node, &usb_host_controllers);

	usb_host = new_usb_hc(XHCI, QCOM_XHCI_TYPE_C0_BASE);
	list_insert_after(&usb_host->list_node, &usb_host_controllers);

	usb_host = new_usb_hc(XHCI, QCOM_XHCI_TYPE_C1_BASE);
	list_insert_after(&usb_host->list_node, &usb_host_controllers);

	usb_host = new_usb_hc(XHCI, QCOM_XHCI_TYPE_C2_BASE);
	list_insert_after(&usb_host->list_node, &usb_host_controllers);

}

__weak bool variant_nvme_supported(void)
{
	if (!lib_sysinfo.pcie_ctrl_base)
		return false;

	return (!fw_config_is_provisioned() ||
		fw_config_probe(FW_CONFIG(STORAGE_TYPE, STORAGE_TYPE_UNKNOWN)) ||
		fw_config_probe(FW_CONFIG(STORAGE_TYPE, STORAGE_TYPE_NVME)));
}

__weak bool variant_ufs_supported(void)
{
	return (!fw_config_is_provisioned() ||
		fw_config_probe(FW_CONFIG(STORAGE_TYPE, STORAGE_TYPE_UNKNOWN)) ||
		fw_config_probe(FW_CONFIG(STORAGE_TYPE, STORAGE_TYPE_UFS)));
}

static void storage_setup(void)
{
	if (CONFIG(DRIVER_STORAGE_NVME) && variant_nvme_supported()) {
		NvmeCtrlr *nvme = new_nvme_ctrlr(variant_get_nvme_pcidev());
		list_insert_after(&nvme->ctrlr.list_node,
				  &fixed_block_dev_controllers);
	}

	if (CONFIG(DRIVER_STORAGE_UFS_QCOM) && variant_ufs_supported()) {
		struct qcom_ufs_ctlr *ufs_host = new_qcom_ufs_ctlr(QCOM_UFS_HCI_BASE);
		list_insert_after(&ufs_host->ufs.bctlr.list_node,
				  &fixed_block_dev_controllers);
	}
}

static void qspi_clock_setup(void)
{
	/* Enable GCC QSPI clock branches (bit 0 = CLK_ENABLE) */
	write32(GCC_QSPI_CNOC_PERIPH_AHB_CBCR, read32(GCC_QSPI_CNOC_PERIPH_AHB_CBCR) | BIT(0));
	write32(GCC_QSPI_CORE_CBCR, read32(GCC_QSPI_CORE_CBCR) | BIT(0));
	write32(GCC_QUPV3_OOB_QSPI_S0_CBCR, read32(GCC_QUPV3_OOB_QSPI_S0_CBCR) | BIT(0));
	write32(GCC_QUPV3_OOB_QSPI_S1_CBCR, read32(GCC_QUPV3_OOB_QSPI_S1_CBCR) | BIT(0));
	write32(GCC_QUPV3_WRAP0_QSPI_S2_CBCR, read32(GCC_QUPV3_WRAP0_QSPI_S2_CBCR) | BIT(0));
	write32(GCC_QUPV3_WRAP0_QSPI_S3_CBCR, read32(GCC_QUPV3_WRAP0_QSPI_S3_CBCR) | BIT(0));
	write32(GCC_QUPV3_WRAP1_QSPI_S2_CBCR, read32(GCC_QUPV3_WRAP1_QSPI_S2_CBCR) | BIT(0));
	write32(GCC_QUPV3_WRAP1_QSPI_S3_CBCR, read32(GCC_QUPV3_WRAP1_QSPI_S3_CBCR) | BIT(0));
	write32(GCC_QUPV3_WRAP2_QSPI_S2_CBCR, read32(GCC_QUPV3_WRAP2_QSPI_S2_CBCR) | BIT(0));
	write32(GCC_QUPV3_WRAP2_QSPI_S3_CBCR, read32(GCC_QUPV3_WRAP2_QSPI_S3_CBCR) | BIT(0));
}

static void flash_setup(void)
{
	/* SPI-NOR Flash driver - GPIO_132 as Chip Select */
	QcomQspi *spi_flash = new_qcom_qspi(QSPI_BASE, (GpioOps *)&new_gpio_output(QSPI_CS)->ops);
	SpiFlash *flash = new_spi_flash(&spi_flash->ops);
	flash_set_ops(&flash->ops);
}

static void ec_setup(void)
{
	SpiOps *ec_spi = &new_qup_spi(variant_get_ec_spi_base())->ops;
	CrosEcBusOps *ec_bus = &new_cros_ec_spi_bus(ec_spi)->ops;
	GpioOps *ec_int = sysinfo_lookup_gpio("EC interrupt", 1,
				new_gpio_input_from_coreboot);
	CrosEc *ec = new_cros_ec(ec_bus, ec_int);
	register_vboot_ec(&ec->vboot);
}

static int tpm_irq_status(void)
{
	static GpioOps *tpm_int = NULL;

	if (!tpm_int)
		tpm_int = sysinfo_lookup_gpio("TPM interrupt", 1,
					new_gpio_latched_from_coreboot);
	return gpio_get(tpm_int);
}

static void tpm_setup(void)
{
	tpm_set_ops(&new_gsc_i2c(&new_qup_i2c(variant_get_gsc_i2c_base())->ops, GSC_I2C_ADDR,
				  tpm_irq_status)->base.ops);
}

static void audio_setup(void)
{
	if (!CONFIG(DRIVER_BUS_SOUNDWIRE_QCOM) || !CONFIG(DRIVER_SOUND_WSA8845_SNDW)
	        || !CONFIG(DRIVER_SOUND_ROUTE) || !CONFIG(DRIVER_SOUND_GPIO_AMP))
	        return;

	Soundwire *swrm0 = new_soundwire(0, (void*)(uintptr_t)SWRM0_BASE_ADDRESS);
	SoundOps *wsa8845_ops = &new_wsa8845_sndw(&swrm0->ops, WSA8845_DEVICE_INDEX, BEEP_DURATION_MS)->ops;
	SoundRoute *sound_route = new_sound_route(wsa8845_ops);
	GpioOps *amp0_enable = sysinfo_lookup_gpio("Speaker 0 enable", 1,
				new_gpio_output_from_coreboot);
	GpioAmpCodec *speaker_amp0 = new_gpio_amp_codec(amp0_enable);
	list_insert_after(&speaker_amp0->component.list_node,
			&sound_route->components);

	/* Enable the second speaker amplifier GPIO when present. */
	GpioOps *amp1_enable = sysinfo_lookup_gpio("Speaker 1 enable", 1,
				new_gpio_output_from_coreboot);
	if (amp1_enable) {
		GpioAmpCodec *speaker_amp1 = new_gpio_amp_codec(amp1_enable);
		list_insert_after(&speaker_amp1->component.list_node,
				&sound_route->components);
	}
	sound_set_ops(&sound_route->ops);
}

static void display_setup(void)
{
	static CleanupFunc dev = {
		&display_teardown,
		CleanupOnHandoff | CleanupOnLegacy,
		NULL
	};
	list_insert_after(&dev.list_node, &cleanup_funcs);
}

static bool board_boot_in_no_battery_mode(void)
{
	return lib_sysinfo.boot_mode == CB_BOOT_MODE_NO_BATTERY;
}

static int board_setup(void)
{
	/*
	 * flag_fetch() will die if it encounters a flag that is not registered,
	 * so we still need to register lid switch even if we don't have a lid.
	 */
	if (CONFIG(DRIVER_EC_CROS))
		flag_replace(FLAG_LIDSW, cros_ec_lid_switch_flag());
	else
		flag_replace(FLAG_LIDSW, new_gpio_high());

	/* stub out required GPIOs for vboot */
	flag_replace(FLAG_PWRSW, new_gpio_low());

	if (CONFIG(DRIVER_POWER_CHROMEEC))
		power_set_ops(&chromec_power_ops);
	else
		power_set_ops(&psci_power_ops);

	usb_setup();

	dt_register_vpd_mac_fixup(vpd_dt_map);

	storage_setup();

	qspi_clock_setup();

	flash_setup();

	if (CONFIG(DRIVER_EC_CROS))
		ec_setup();

	if (CONFIG(DRIVER_TPM_GOOGLE_TI50))
		tpm_setup();

	audio_setup();

	display_setup();

	/* TODO: Need to drop kernel cmdline */
	commandline_append("reboot=warm");
	printf("Calypso: adding `reboot=warm` to kernel cmdline\n");

	/* Override kernel cmdline for UART based console w/ serial console available */
	if (lib_sysinfo.has_serial_console) {
		commandline_append("earlycon console=ttyMSM0,115200");
		printf("Calypso: adding `earlycon console=ttyMSM0,115200` to kernel cmdline\n");
	}

	if (board_boot_in_no_battery_mode()) {
		commandline_append("cpufreq.default_governor=powersave");
		printf("Calypso: Overriding CPU Governor\n");
	}

	return 0;
}

INIT_FUNC(board_setup);

/*
 * Probe fixed storage before the recovery UI starts.
 * TODO (b/575659824): Remove this when recovery image supports UFS probing
 */
static int recovery_init_fixed_storage(LateInitFunc *init)
{
	if (vboot_get_context()->boot_mode != VB2_BOOT_MODE_MANUAL_RECOVERY)
		return 0;

	get_all_bdevs(BLOCKDEV_FIXED, NULL);

	return 0;
}
LATE_INIT_FUNC(recovery_init_fixed_storage);
