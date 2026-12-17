/* SPDX-License-Identifier: GPL-2.0 */

#include <assert.h>
#include <libpayload.h>

#include "base/device_tree.h"
#include "base/init_funcs.h"
#include "boot/commandline.h"
#include "drivers/bus/i2c/mtk_i2c.h"
#include "drivers/bus/spi/mtk.h"
#include "drivers/bus/i2s/mtk_v3.h"
#include "drivers/bus/usb/usb.h"
#include "drivers/ec/cros/ec.h"
#include "drivers/ec/cros/spi.h"
#include "drivers/ec/rts5453/rts5453.h"
#include "drivers/flash/mtk_snfc.h"
#include "drivers/gpio/mtk_gpio.h"
#include "drivers/gpio/sysinfo.h"
#include "drivers/power/psci.h"
#include "drivers/sound/i2s.h"
#include "drivers/sound/nau8318.h"
#include "drivers/sound/rt5645.h"
#include "drivers/sound/tas2563.h"
#include "drivers/storage/mtk_mmc.h"
#include "drivers/storage/mtk_ufs.h"
#include "drivers/tpm/google/i2c.h"
#include "drivers/tpm/tpm.h"
#include "drivers/video/display.h"
#include "drivers/video/mtk_ddp.h"
#include "vboot/util/flag.h"
#include "vboot/util/memory.h"

static int fix_device_tree(struct device_tree_fixup *fixup, struct device_tree *tree)
{
	static const char *const reserved_mem[] = {"reserved-memory", "bootlogo", NULL};
	struct device_tree_node *node;
	uint32_t addr_cells = 2, size_cells = 1;
	struct cb_framebuffer *fb = &lib_sysinfo.framebuffer;

	uint64_t fb_addr = fb->physical_address;
	uint64_t fb_size = fb->bytes_per_line * fb->y_resolution;

	node = dt_find_node(tree->root, reserved_mem, &addr_cells, &size_cells,
			    /* create */ 1);

	if (!node) {
		printf("Failed to add reserved-memory node for Boot Logo\n");
		return -1;
	}

	dt_add_reg_prop(node, &fb_addr, &fb_size, 1, addr_cells, size_cells);
	dt_add_iommu_addr_prop(node, &fb_addr, &fb_size, 1, addr_cells, size_cells);
	dt_add_bin_prop(node, "no-map", NULL, 0);

	return 0;
}

static struct device_tree_fixup reserve_framebuffer_fixup = {
	.fixup = fix_device_tree,
};

/*
 * The kernel DT keeps the secure CMA region (secure-region@a3000000) small
 * enough to end at or below 0xd0000000, where RO firmware on shipped devices
 * loads the kernel buffer in recovery mode. RO cannot be updated, so RW
 * firmware that moved CONFIG_KERNEL_START up enlarges the region at boot.
 */
#define SECURE_REGION_BASE	0xa3000000ULL
/* Kernel CMA areas must be aligned to the pageblock size (up to 4 MiB). */
#define CMA_ALIGNMENT		(4 * MiB)

_Static_assert(CONFIG_RAURU_SECURE_REGION_SIZE % CMA_ALIGNMENT == 0,
	       "Secure region size is not CMA aligned");
_Static_assert(CONFIG_RAURU_SECURE_REGION_SIZE == 0 ||
	       SECURE_REGION_BASE + CONFIG_RAURU_SECURE_REGION_SIZE <=
	       CONFIG_KERNEL_START,
	       "Secure region overlaps the kernel buffer");

static bool node_has_prop(const struct device_tree_node *node,
			  const char *name)
{
	struct device_tree_property *prop;

	list_for_each(prop, node->properties, list_node) {
		if (!strcmp(prop->prop.name, name))
			return true;
	}
	return false;
}

static int resize_secure_region(struct device_tree_fixup *fixup,
				struct device_tree *tree)
{
	static const char *const path[] = {"reserved-memory",
					   "secure-region@a3000000", NULL};
	struct device_tree_node *node;
	struct device_tree_region regions[2];
	uint32_t addr_cells, size_cells;
	uint64_t addr, size;

	node = dt_find_node(tree->root, path, &addr_cells, &size_cells,
			    /* create */ 0);
	if (!node)
		return 0;

	/*
	 * Growing an idle reusable CMA pool costs nothing, but growing a
	 * no-map carveout (e.g. the ChromeOS one) would lose that RAM.
	 */
	if (!node_has_prop(node, "reusable") || node_has_prop(node, "no-map")) {
		printf("%s: not a reusable CMA region, not resized\n", __func__);
		return 0;
	}

	if (dt_read_reg_prop(node, addr_cells, size_cells, regions,
			     ARRAY_SIZE(regions)) != 1) {
		printf("%s: unexpected reg, not resized\n", __func__);
		return 0;
	}

	addr = regions[0].addr;
	size = MAX(regions[0].size, (uint64_t)CONFIG_RAURU_SECURE_REGION_SIZE);
	if (size == regions[0].size)
		return 0;

	if (addr + size > CONFIG_KERNEL_START) {
		printf("%s: would overlap the kernel buffer, not resized\n",
		       __func__);
		return 0;
	}

	dt_add_reg_prop(node, &addr, &size, 1, addr_cells, size_cells);
	printf("%s: [%#llx, %#llx)\n", __func__, (unsigned long long)addr,
	       (unsigned long long)(addr + size));

	return 0;
}

static struct device_tree_fixup secure_region_fixup = {
	.fixup = resize_secure_region,
};

static int tpm_irq_status(void)
{
	static GpioOps *tpm_int;
	if (!tpm_int)
		tpm_int = sysinfo_lookup_gpio("TPM interrupt", 1,
					      new_mtk_eint);
	assert(tpm_int);
	return gpio_get(tpm_int);
}

static void enable_usb_vbus(struct UsbHostController *usb_host)
{
	/*
	 * To avoid USB detection issue, assert GPIO AP_XHCI_INIT_DONE
	 * to notify EC to enable USB VBUS when xHCI is initialized.
	 */
	GpioOps *pdn = sysinfo_lookup_gpio("XHCI init done", 1,
					   new_mtk_gpio_output);

	if (pdn) {
		gpio_set(pdn, 1);

		/* After USB VBUS is enabled, delay 500ms for USB detection. */
		mdelay(500);
	}
}

static void setup_tas2563(GpioOps *spk_rst_l)
{
	MtkI2s *i2so1 = new_mtk_i2s(0x1A110000, 2, 32 * KHz, 16, 16, AFE_I2S_O4);
	I2sSource *i2s_source = new_i2s_source(&i2so1->ops, 32 * KHz, 2, 8000);
	SoundRoute *sound_route = new_sound_route(&i2s_source->ops);
	MTKI2c *i2c3 = new_mtk_i2c(0x13150000, 0x163C0000, I2C_APDMA_ASYNC);
	Tas2563Codec *speaker_wl = new_tas2563_codec(&i2c3->ops, 0x4d, 0, 0);
	Tas2563Codec *speaker_tl = new_tas2563_codec(&i2c3->ops, 0x4f, 0, 0);
	Tas2563Codec *speaker_wr = new_tas2563_codec(&i2c3->ops, 0x4c, 1, 0);
	Tas2563Codec *speaker_tr = new_tas2563_codec(&i2c3->ops, 0x4e, 1, 0);

	gpio_set(spk_rst_l, 0);

	/* Delay 1ms for I2C ready */
	mdelay(1);
	list_insert_after(&speaker_wl->component.list_node,
			  &sound_route->components);
	list_insert_after(&speaker_tl->component.list_node,
			  &sound_route->components);
	list_insert_after(&speaker_wr->component.list_node,
			  &sound_route->components);
	list_insert_after(&speaker_tr->component.list_node,
			  &sound_route->components);

	sound_set_ops(&sound_route->ops);
}

static void setup_alc5645(void)
{
	MtkI2s *i2so0 = new_mtk_i2s(0x1A110000, 2, 48000, 16, 16, AFE_I2S_O6);
	I2sSource *i2s_source = new_i2s_source(&i2so0->ops, 48000, 2, 8000);
	SoundRoute *sound_route = new_sound_route(&i2s_source->ops);

	MTKI2c *i2c3 = new_mtk_i2c(0x13150000, 0x163C0000, I2C_APDMA_ASYNC);
	rt5645Codec *rt5645 = new_rt5645_codec(&i2c3->ops, 0x1A);

	list_insert_after(&rt5645->component.list_node,
			  &sound_route->components);
	list_insert_after(&i2so0->component.list_node,
			  &sound_route->components);

	sound_set_ops(&sound_route->ops);
}

static void sound_setup(void)
{
	GpioOps *spk_reset = sysinfo_lookup_gpio("speaker reset", 1,
						 new_mtk_gpio_output);
	GpioOps *spk_en = sysinfo_lookup_gpio("speaker enable", 1,
					      new_mtk_gpio_output);
	GpioOps *beep_en = sysinfo_lookup_gpio("beep enable", 1,
					       new_mtk_gpio_output);

	if (spk_en && beep_en) {
		printf("setup amps nau8318\n");
		nau8318Codec *nau8318 = new_nau8318_codec(spk_en, beep_en);
		sound_set_ops(&nau8318->ops);
	} else if (spk_reset) {
		printf("setup amps tas2563\n");
		setup_tas2563(spk_reset);
	} else {
		printf("setup amps alc5645\n");
		setup_alc5645();
	}
}

static int board_backlight_update(DisplayOps *me, bool enable)
{
	GpioOps *pwm_control = sysinfo_lookup_gpio("PWM control", 1,
						    new_mtk_gpio_output);
	GpioOps *backlight_en = sysinfo_lookup_gpio("backlight enable", 1,
						    new_mtk_gpio_output);

	/* TODO: Add eDP AUX for backlight control */
	if (pwm_control)
		gpio_set(pwm_control, enable);
	else
		printf("%s: Use eDP AUX to control panel backlight\n", __func__);

	if (backlight_en)
		gpio_set(backlight_en, enable);

	return 0;
}

static int board_setup(void)
{
	sysinfo_install_flags(new_mtk_gpio_input);
	power_set_ops(&psci_power_ops);

	/* Set up TPM */
	MTKI2c *i2c1 = new_mtk_i2c(0x13930000, 0x16380000, I2C_APDMA_ASYNC);
	GscI2c *tpm = new_gsc_i2c(&i2c1->ops, GSC_I2C_ADDR, &tpm_irq_status);
	tpm_set_ops(&tpm->base.ops);

	/* Set up EC */
	flag_replace(FLAG_LIDSW, cros_ec_lid_switch_flag());
	if (!CONFIG(DETACHABLE))
		flag_replace(FLAG_PWRSW, cros_ec_power_btn_flag());

	GpioOps *spi1_cs = new_gpio_not(new_mtk_gpio_output(PAD_SPI1_CSB));
	MtkSpi *spi1 = new_mtk_spi(0x16130000, spi1_cs);
	CrosEcSpiBus *cros_ec_spi_bus = new_cros_ec_spi_bus(&spi1->ops);
	GpioOps *ec_int = sysinfo_lookup_gpio("EC interrupt", 1,
					      new_mtk_gpio_input);
	CrosEc *cros_ec = new_cros_ec(&cros_ec_spi_bus->ops, ec_int);
	register_vboot_ec(&cros_ec->vboot);

	sound_setup();

	/* Set up NOR flash ops */
	MtkNorFlash *nor_flash = new_mtk_nor_flash(0x16340000);
	flash_set_ops(&nor_flash->ops);

	/* Set up SD card */
	MtkMmcTuneReg sd_card_tune_reg = {
		.msdc_iocon = 0x0,
		.pad_tune = 0x0,
	};
	GpioOps *card_detect_ops = sysinfo_lookup_gpio("SD card detect", 1,
						       new_mtk_gpio_input);
	if (!card_detect_ops) {
		printf("%s: SD card detect GPIO not found\n", __func__);
	} else {
		MtkMmcHost *sd_card = new_mtk_mmc_host(0x16310000,
						       0x138a0000,
						       200 * MHz,
						       25 * MHz,
						       sd_card_tune_reg,
						       4, 1, card_detect_ops,
						       MTK_MMC_V2);

		list_insert_after(&sd_card->mmc.ctrlr.list_node,
				  &removable_block_dev_controllers);
	}

	/* Set up UFS ops */
	MtkUfsCtlr *ufs_host = new_mtk_ufs_ctlr(0x16810000, 0);
	list_insert_after(&ufs_host->ufs.bctlr.list_node, &fixed_block_dev_controllers);

	/* Set up USB */
	UsbHostController *usb_host = new_usb_hc(XHCI, 0x16700000);
	set_usb_init_callback(usb_host, enable_usb_vbus);
	list_insert_after(&usb_host->list_node, &usb_host_controllers);

	/* Set display ops */
	if (display_init_required()) {
		uintptr_t ovl_base1 = 0;
		uintptr_t blender_base1 = 0;

		if (lib_sysinfo.framebuffer.flags.has_dual_pipe) {
			ovl_base1 = 0x32c50000;
			blender_base1 = 0x32ce0000;
		}
		MtkDisplay *display = new_mtk_display(
			board_backlight_update, NULL, 0x32850000, 2, 0x328e0000,
			ovl_base1, blender_base1, 0, 0);
		display_set_ops(&display->ops);

		list_insert_after(&reserve_framebuffer_fixup.list_node, &device_tree_fixups);
	} else {
		printf("[%s] no display_init_required()!\n", __func__);
	}

	if (!CONFIG(ANDROID_MTE)) {
		/* Disable MTE support for ChromeOS. b:375543707 */
		commandline_append("arm64.nomte");
		/* The tag storage may be reserved in coreboot stage.
		   Free tag storage when MTE is disabled. */
		memory_free_tag_storage();
	}

	if (CONFIG_RAURU_SECURE_REGION_SIZE)
		list_insert_after(&secure_region_fixup.list_node, &device_tree_fixups);

	return 0;
}

INIT_FUNC(board_setup);
