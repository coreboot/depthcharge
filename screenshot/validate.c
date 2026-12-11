// SPDX-License-Identifier: GPL-2.0

#include <libpayload.h>
#include <lp_vboot.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sysinfo.h>
#include <tests/vboot/common.h>
#include <vb2_api.h>

#include "archive.h"
#include "debug/firmware_shell/common.h"
#include "fastboot/fastboot.h"
#include "io.h"
#include "vboot/load_kernel.h"
#include "vboot/ui.h"

#define BYTES_PER_PIXEL 3
#define FB_WIDTH 1920
#define FB_HEIGHT 1080
#define CONTEXT_LABEL_MAX 256
#define CASE_LOG_MAX 8192

static unsigned char framebuffer[FB_HEIGHT * FB_WIDTH * BYTES_PER_PIXEL];

struct sysinfo_t lib_sysinfo = {
	.framebuffer = {
		.y_resolution = FB_HEIGHT,
		.x_resolution = FB_WIDTH,
		.bits_per_pixel = BYTES_PER_PIXEL * 8,
		.bytes_per_line = BYTES_PER_PIXEL * FB_WIDTH,
		.physical_address = (uintptr_t)framebuffer,
		.red_mask_pos = 0,
		.red_mask_size = 8,
		.green_mask_pos = 8,
		.green_mask_size = 8,
		.blue_mask_pos = 16,
		.blue_mask_size = 8,
	},
};

enum ui_scope {
	SCOPE_SKIP = 0,
	SCOPE_RO = 1 << 0,
	SCOPE_RW = 1 << 1,
	SCOPE_BOTH = SCOPE_RO | SCOPE_RW,
};

/*
 * Deliberately omit a default case so -Werror=switch breaks the build whenever
 * a new enum ui_screen value is added without being classified here.
 */
static enum ui_scope get_screen_scope(enum ui_screen id)
{
	switch (id) {
	case UI_SCREEN_FIRMWARE_SYNC:
	case UI_SCREEN_DEBUG_INFO:
	case UI_SCREEN_FIRMWARE_LOG:
	case UI_SCREEN_FASTBOOT:
		return SCOPE_BOTH;
	case UI_SCREEN_RECOVERY_BROKEN:
	case UI_SCREEN_RECOVERY_SELECT:
	case UI_SCREEN_RECOVERY_INVALID:
	case UI_SCREEN_RECOVERY_TO_DEV:
	case UI_SCREEN_RECOVERY_ROLLBACK_ERROR:
	case UI_SCREEN_RECOVERY_DISK_STEP1:
	case UI_SCREEN_RECOVERY_DISK_STEP2:
	case UI_SCREEN_RECOVERY_DISK_STEP3:
		return SCOPE_RO;
	case UI_SCREEN_DEVELOPER_MODE:
	case UI_SCREEN_DEVELOPER_TO_NORM:
	case UI_SCREEN_DEVELOPER_BOOT_EXTERNAL:
	case UI_SCREEN_DEVELOPER_INVALID_DISK:
	case UI_SCREEN_DEVELOPER_SELECT_ALTFW:
	case UI_SCREEN_DIAGNOSTICS:
	case UI_SCREEN_DIAGNOSTICS_STORAGE_HEALTH:
	case UI_SCREEN_DIAGNOSTICS_STORAGE_TEST_SHORT:
	case UI_SCREEN_DIAGNOSTICS_STORAGE_TEST_EXTENDED:
	case UI_SCREEN_DIAGNOSTICS_MEMORY_QUICK:
	case UI_SCREEN_DIAGNOSTICS_MEMORY_FULL:
		return SCOPE_RW;
	case UI_SCREEN_DEPRECATED_ADVANCED_OPTIONS:
	case UI_SCREEN_DEPRECATED_LANGUAGE_SELECT:
	case UI_SCREEN_DEPRECATED_RECOVERY_PHONE_STEP1:
	case UI_SCREEN_DEPRECATED_RECOVERY_PHONE_STEP2:
		return SCOPE_SKIP;
	}
	return SCOPE_BOTH;
}

/*
 * Deliberately omit a default case so -Werror=switch breaks the build whenever
 * a new enum ui_error value is added without being classified here.
 */
static enum ui_scope get_error_info(enum ui_error code, const char **name)
{
	switch (code) {
	case UI_ERROR_NONE:
		*name = "NONE";
		return SCOPE_SKIP;
	case UI_ERROR_NBR_BOOT_FAILED:
		*name = "NBR_BOOT_FAILED";
		return SCOPE_RO;
	case UI_ERROR_DEV_MODE_ALREADY_ENABLED:
		*name = "DEV_MODE_ALREADY_ENABLED";
		return SCOPE_RO;
	case UI_ERROR_UNTRUSTED_CONFIRMATION:
		*name = "UNTRUSTED_CONFIRMATION";
		return SCOPE_RO;
	case UI_ERROR_TO_NORM_NOT_ALLOWED:
		*name = "TO_NORM_NOT_ALLOWED";
		return SCOPE_RW;
	case UI_ERROR_DEV_BOOT_NOT_ALLOWED:
		*name = "DEV_BOOT_NOT_ALLOWED";
		return SCOPE_RW;
	case UI_ERROR_INTERNAL_BOOT_FAILED:
		*name = "INTERNAL_BOOT_FAILED";
		return SCOPE_RW;
	case UI_ERROR_EXTERNAL_BOOT_DISABLED:
		*name = "EXTERNAL_BOOT_DISABLED";
		return SCOPE_RW;
	case UI_ERROR_ALTFW_DISABLED:
		*name = "ALTFW_DISABLED";
		return SCOPE_RW;
	case UI_ERROR_ALTFW_EMPTY:
		*name = "ALTFW_EMPTY";
		return SCOPE_RW;
	case UI_ERROR_ALTFW_FAILED:
		*name = "ALTFW_FAILED";
		return SCOPE_RW;
	case UI_ERROR_DEBUG_LOG:
		*name = "DEBUG_LOG";
		return SCOPE_BOTH;
	case UI_ERROR_FIRMWARE_LOG:
		*name = "FIRMWARE_LOG";
		return SCOPE_BOTH;
	case UI_ERROR_DIAGNOSTICS:
		*name = "DIAGNOSTICS";
		return SCOPE_RW;
	case UI_ERROR_DEV_MODE_OEM_LOCK:
		*name = "DEV_MODE_OEM_LOCK";
		return SCOPE_RW;
	case UI_ERROR_COUNT:
		*name = "COUNT";
		return SCOPE_SKIP;
	}
	*name = "UNKNOWN";
	return SCOPE_BOTH;
}

static bool g_verbose;
static bool g_battery_low;
static vb2_error_t g_load_kernel_rv = VB2_SUCCESS;
static char g_current_context[CONTEXT_LABEL_MAX] = "init";
static char g_case_log[CASE_LOG_MAX];
static size_t g_case_log_len;

static void __printf(1, 2) host_outf(const char *fmt, ...)
{
	char buf[1024];
	va_list args;
	int n;

	va_start(args, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	if (n > 0) {
		size_t len = (size_t)n < sizeof(buf) ? (size_t)n :
						       sizeof(buf) - 1;
		host_write_stdout(buf, len);
	}
}

static void __printf(1, 2) host_errf(const char *fmt, ...)
{
	char buf[1024];
	va_list args;
	int n;

	va_start(args, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	if (n > 0) {
		size_t len = (size_t)n < sizeof(buf) ? (size_t)n :
						       sizeof(buf) - 1;
		host_write_stderr(buf, len);
	}
}

void console_write(const void *buffer, size_t count)
{
	const char *ptr = buffer;

	if (g_verbose)
		host_write_stdout(ptr, count);

	if (g_case_log_len < sizeof(g_case_log)) {
		size_t avail = sizeof(g_case_log) - g_case_log_len;
		size_t copy = count < avail ? count : avail;

		memcpy(g_case_log + g_case_log_len, ptr, copy);
		g_case_log_len += copy;
	}
}

void serial_console_init(void)
{
}

void serial_putchar(unsigned int c)
{
}

bool dc_dev_firmware_shell_enabled(void)
{
	return true;
}

int ui_is_battery_low(void)
{
	return g_battery_low;
}

vb2_gbb_flags_t vb2api_gbb_get_flags(struct vb2_context *ctx)
{
	return 0;
}

vb2_error_t vb2api_gbb_read_hwid(struct vb2_context *ctx, char *hwid,
				 uint32_t *size)
{
	const char *id = "EXAMPLE";

	if (!size || *size == 0)
		return VB2_ERROR_INVALID_PARAMETER;

	snprintf(hwid, *size, "%s", id);
	*size = strlen(hwid);
	return VB2_SUCCESS;
}

int vb2api_diagnostic_ui_enabled(struct vb2_context *ctx)
{
	return 1;
}

vb2_error_t vboot_load_kernel(struct vb2_context *ctx, blockdev_type_t type,
			      struct vb2_kernel_params *kparams)
{
	return g_load_kernel_rv;
}

vb2_error_t vboot_load_nbr_kernel(struct vb2_context *ctx, uint32_t nbr_flags,
				  struct vb2_kernel_params *kparams)
{
	return VB2_SUCCESS;
}

static void cleanup_ui_context(struct ui_context *ui)
{
	if (ui->state) {
		ui_screen_cleanup(ui);
		if (ui->state->log.type == UI_LOG_TYPE_STATIC) {
			free(ui->state->log.impl.static_log.page_start);
			free(ui->state->log.impl.static_log.anchor_info
				     .per_page_count);
		}
		free(ui->state);
		ui->state = NULL;
	}
	if (ui->language_menu.items) {
		for (size_t i = 0; i < ui->language_menu.num_items; i++)
			free((void *)ui->language_menu.items[i].file);
		free((void *)ui->language_menu.items);
		ui->language_menu.items = NULL;
		ui->language_menu.num_items = 0;
	}
	if (ui->bootloader_menu.items) {
		free((void *)ui->bootloader_menu.items);
		ui->bootloader_menu.items = NULL;
		ui->bootloader_menu.num_items = 0;
	}
	free(ui->debug_info_str);
	ui->debug_info_str = NULL;
	free(ui->storage_health_str);
	ui->storage_health_str = NULL;
	free(ui->storage_test_log_str);
	ui->storage_test_log_str = NULL;
}

static void begin_case(const char *ctx_label)
{
	snprintf(g_current_context, sizeof(g_current_context), "%s", ctx_label);
	g_case_log_len = 0;
}

static bool end_case(vb2_error_t rv, unsigned int *total_cases,
		     unsigned int *failed_cases)
{
	(*total_cases)++;
	if (rv != VB2_SUCCESS) {
		(*failed_cases)++;
		host_errf("FAIL [%s]: returned vb2_error_t %#x\n",
			  g_current_context, rv);
		if (g_case_log_len > 0) {
			host_write_stderr(g_case_log, g_case_log_len);
			if (g_case_log[g_case_log_len - 1] != '\n')
				host_write_stderr("\n", 1);
		}
	}
	g_case_log_len = 0;
	snprintf(g_current_context, sizeof(g_current_context), "idle");
	return rv == VB2_SUCCESS;
}

static void validate_sub_menus(struct ui_context *ui, const char *pass_name,
			       const char *locale_code,
			       const char *screen_name,
			       bool *checked_lang_menu,
			       unsigned int *total_cases,
			       unsigned int *failed_cases)
{
	const struct ui_menu *menu = ui_get_menu(ui);
	char label[192];

	if (!menu)
		return;

	for (size_t idx = 0; idx < menu->num_items; idx++) {
		const struct ui_menu_item *item = &menu->items[idx];
		vb2_error_t rv;

		if (UI_GET_BIT(ui->state->menu_state.hidden_item_mask, idx))
			continue;
		if (item->type == UI_MENU_ITEM_TYPE_LANGUAGE) {
			if (*checked_lang_menu)
				continue;
			*checked_lang_menu = true;
		} else if (item->type != UI_MENU_ITEM_TYPE_H2_DROPDOWN) {
			continue;
		}

		snprintf(label, sizeof(label), "%s/%s/%s/submenu:%s",
			 pass_name, locale_code, screen_name,
			 item->name ? item->name : "unknown");
		begin_case(label);

		ui->state->menu_state.focused_item = idx;
		rv = ui_menu_select(ui);
		if (rv == VB2_REQUEST_UI_CONTINUE)
			rv = VB2_SUCCESS;
		if (rv == VB2_SUCCESS && !ui->state->is_sub_menu_active) {
			rv = VB2_ERROR_UNKNOWN;
		} else if (rv == VB2_SUCCESS) {
			rv = ui_display(ui, NULL);

			/*
			 * If the sub-menu has more items than fit at once,
			 * also focus the last visible item to draw scrolled
			 * entries.
			 */
			const struct ui_menu *sub =
				ui->state->sub_menu_state.menu;
			if (rv == VB2_SUCCESS && sub &&
			    sub->num_items > UI_SUB_MENU_MAX_ITEMS) {
				uint32_t last = sub->num_items - 1;

				while (last > 0 &&
				       UI_GET_BIT(ui->state->sub_menu_state
							  .hidden_item_mask,
						  last))
					last--;
				ui->state->sub_menu_state.focused_item = last;
				rv = ui_display(ui, NULL);
			}

			ui_menu_close_sub_menu(ui);
		}
		end_case(rv, total_cases, failed_cases);
	}
}

static void validate_fastboot_variants(struct ui_context *ui,
				       const char *pass_name,
				       const char *locale_code,
				       unsigned int *total_cases,
				       unsigned int *failed_cases)
{
	struct FastbootOps tcp_fb = {
		.type = FASTBOOT_TCP_CONN,
		.serial = "192.0.2.1",
	};
	struct FastbootOps usb_fb = {
		.type = FASTBOOT_USB_CONN,
		.serial = "0123456789ABCDEF",
	};
	char label[128];

	snprintf(label, sizeof(label), "%s/%s/FASTBOOT/tcp",
		 pass_name, locale_code);
	begin_case(label);
	ui->state->fb_session = &tcp_fb;
	end_case(ui_display(ui, NULL), total_cases, failed_cases);

	snprintf(label, sizeof(label), "%s/%s/FASTBOOT/usb",
		 pass_name, locale_code);
	begin_case(label);
	ui->state->fb_session = &usb_fb;
	end_case(ui_display(ui, NULL), total_cases, failed_cases);

	ui->state->fb_session = NULL;
}

static void validate_recovery_disk_step1_low_bat(struct ui_context *ui,
						 const char *pass_name,
						 const char *locale_code,
						 unsigned int *total_cases,
						 unsigned int *failed_cases)
{
	char label[128];

	snprintf(label, sizeof(label), "%s/%s/Disk recovery step 1/low_bat",
		 pass_name, locale_code);
	begin_case(label);
	g_battery_low = true;
	end_case(ui_display(ui, NULL), total_cases, failed_cases);
	g_battery_low = false;
}

static void validate_error_boxes(struct vb2_context *ctx,
				 enum ui_scope pass_scope,
				 const char *pass_name,
				 const char *locale_code,
				 unsigned int *total_cases,
				 unsigned int *failed_cases)
{
	enum ui_screen base_screen = pass_scope == SCOPE_RO ?
					     UI_SCREEN_RECOVERY_SELECT :
					     UI_SCREEN_DEVELOPER_MODE;
	struct ui_context ui = { 0 };
	char label[128];
	vb2_error_t rv;

	snprintf(label, sizeof(label), "%s/%s/errors/init",
		 pass_name, locale_code);
	begin_case(label);
	rv = ui_init_context(&ui, ctx, base_screen);
	if (!end_case(rv, total_cases, failed_cases)) {
		cleanup_ui_context(&ui);
		return;
	}

	for (enum ui_error code = UI_ERROR_NONE + 1; code < UI_ERROR_COUNT;
	     code++) {
		const char *err_name = NULL;

		if (!(get_error_info(code, &err_name) & pass_scope))
			continue;

		snprintf(label, sizeof(label), "%s/%s/error/%s",
			 pass_name, locale_code, err_name);
		begin_case(label);
		ui.state->error_code = code;
		rv = ui_display(&ui, NULL);
		end_case(rv, total_cases, failed_cases);
	}

	cleanup_ui_context(&ui);
}

static void validate_battery_states(struct vb2_context *ctx,
				    enum ui_screen base_screen,
				    bool allow_missing,
				    unsigned int *total_cases,
				    unsigned int *failed_cases)
{
	struct ui_context ui = { 0 };
	char label[128];
	vb2_error_t rv;

	begin_case("battery/init");
	rv = ui_init_context(&ui, ctx, base_screen);
	if (rv == VB2_SUCCESS)
		rv = ui_display(&ui, NULL);
	if (!end_case(rv, total_cases, failed_cases)) {
		cleanup_ui_context(&ui);
		return;
	}

	for (int charging = 0; charging <= 1; charging++) {
		for (uint32_t level = 0; level <= 100; level++) {
			const struct ui_battery battery = {
				.present = true,
				.level = level,
				.charging = charging,
			};

			snprintf(label, sizeof(label),
				 "battery/charging=%d,level=%u",
				 charging, level);
			begin_case(label);
			rv = ui_draw_battery(&battery);
			if (allow_missing &&
			    rv == VB2_ERROR_UI_MISSING_IMAGE)
				rv = VB2_SUCCESS;
			end_case(rv, total_cases, failed_cases);
		}
	}

	cleanup_ui_context(&ui);
}

static void validate_pass_for_locale(struct vb2_context *ctx,
				     enum ui_scope pass_scope,
				     const char *pass_name,
				     const struct ui_locale *locale,
				     const struct ui_screen_info *const *screens,
				     size_t num_screens,
				     unsigned int *total_cases,
				     unsigned int *failed_cases)
{
	bool checked_lang_menu = false;

	if (pass_scope == SCOPE_RO) {
		ctx->flags = VB2_CONTEXT_RECOVERY_MODE |
			     VB2_CONTEXT_FASTBOOT_ALLOWED;
		set_boot_mode(ctx, VB2_BOOT_MODE_MANUAL_RECOVERY);
	} else {
		ctx->flags = VB2_CONTEXT_DEVELOPER_MODE |
			     VB2_CONTEXT_DEV_BOOT_ALLOWED |
			     VB2_CONTEXT_DEV_BOOT_EXTERNAL_ALLOWED |
			     VB2_CONTEXT_DEV_BOOT_ALTFW_ALLOWED |
			     VB2_CONTEXT_FASTBOOT_ALLOWED;
		set_boot_mode(ctx, VB2_BOOT_MODE_DEVELOPER);
	}
	vb2api_nv_set(ctx, VB2_NV_LOCALIZATION_INDEX, locale->id);

	for (size_t s = 0; s < num_screens; s++) {
		const struct ui_screen_info *screen = screens[s];
		const char *screen_name;
		struct ui_context ui = { 0 };
		char label[128];
		vb2_error_t rv;

		if (!screen || !(get_screen_scope(screen->id) & pass_scope))
			continue;

		screen_name = screen->name ? screen->name : "unknown";
		snprintf(label, sizeof(label), "%s/%s/%s",
			 pass_name, locale->code, screen_name);
		begin_case(label);
		if (screen->id == UI_SCREEN_DEVELOPER_BOOT_EXTERNAL)
			g_load_kernel_rv = VB2_ERROR_LK_NO_DISK_FOUND;
		else if (screen->id == UI_SCREEN_DEVELOPER_INVALID_DISK)
			g_load_kernel_rv = VB2_ERROR_LK_INVALID_KERNEL_FOUND;
		else
			g_load_kernel_rv = VB2_SUCCESS;
		rv = ui_init_context(&ui, ctx, screen->id);
		g_load_kernel_rv = VB2_SUCCESS;
		if (rv == VB2_SUCCESS)
			rv = ui_display(&ui, NULL);
		end_case(rv, total_cases, failed_cases);

		if (rv == VB2_SUCCESS && ui.state) {
			if (screen->id == UI_SCREEN_FASTBOOT)
				validate_fastboot_variants(
					&ui, pass_name, locale->code,
					total_cases, failed_cases);
			else if (screen->id == UI_SCREEN_RECOVERY_DISK_STEP1)
				validate_recovery_disk_step1_low_bat(
					&ui, pass_name, locale->code,
					total_cases, failed_cases);
			validate_sub_menus(&ui, pass_name, locale->code,
					   screen_name, &checked_lang_menu,
					   total_cases, failed_cases);
		}
		cleanup_ui_context(&ui);
	}

	validate_error_boxes(ctx, pass_scope, pass_name, locale->code,
			     total_cases, failed_cases);
}

static void usage(const char *prog)
{
	host_errf("Usage: %s --ro-dir <dir> [--rw-dir <dir>] [--skip-ro-screens]\n"
		  "          [--locale <code|all>] [--verbose]\n",
		  prog);
}

static const char *next_arg(int argc, char *argv[], int *idx)
{
	if (*idx + 1 >= argc) {
		host_errf("ERROR: Missing value for '%s'\n", argv[*idx]);
		usage(argv[0]);
		return NULL;
	}
	return argv[++(*idx)];
}

int main(int argc, char *argv[])
{
	const char *ro_dir = NULL;
	const char *rw_dir = NULL;
	const char *locale_filter = "all";
	bool skip_ro_screens = false;
	size_t num_screens = 0;
	const struct ui_screen_info *const *all_screens;
	struct vb2_context *ctx;
	uint32_t locale_count;
	uint32_t locales_checked = 0;
	unsigned int total_cases = 0;
	unsigned int failed_cases = 0;
	bool checked_battery = false;

	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
			usage(argv[0]);
			return 0;
		} else if (!strcmp(argv[i], "--verbose") ||
			   !strcmp(argv[i], "-v")) {
			g_verbose = true;
		} else if (!strcmp(argv[i], "--skip-ro-screens")) {
			skip_ro_screens = true;
		} else if (!strcmp(argv[i], "--ro-dir")) {
			ro_dir = next_arg(argc, argv, &i);
			if (!ro_dir)
				return 2;
		} else if (!strcmp(argv[i], "--rw-dir")) {
			rw_dir = next_arg(argc, argv, &i);
			if (!rw_dir)
				return 2;
		} else if (!strcmp(argv[i], "--locale")) {
			locale_filter = next_arg(argc, argv, &i);
			if (!locale_filter)
				return 2;
		} else {
			host_errf("ERROR: Unknown option '%s'\n", argv[i]);
			usage(argv[0]);
			return 2;
		}
	}

	if (!ro_dir) {
		usage(argv[0]);
		return 2;
	}
	if (!host_dir_exists(ro_dir)) {
		host_errf("ERROR: --ro-dir '%s' does not exist\n", ro_dir);
		return 2;
	}
	if (rw_dir && !host_dir_exists(rw_dir)) {
		host_errf("ERROR: --rw-dir '%s' does not exist\n", rw_dir);
		return 2;
	}
	if (!rw_dir)
		host_errf("NOTE: --rw-dir not specified; boards with "
			  "split_ratio > 0 may fail on RW screens\n");

	screenshot_archive_set_dirs(ro_dir, rw_dir);
	ctx = vboot_get_context();

	begin_case("locales");
	locale_count = ui_get_locale_count();
	if (!end_case(locale_count > 0 ? VB2_SUCCESS :
					 VB2_ERROR_UI_INVALID_ARCHIVE,
		      &total_cases, &failed_cases)) {
		screenshot_archive_clear_cache();
		return 1;
	}

	all_screens = ui_get_all_screens(&num_screens);
	if (!all_screens || num_screens == 0) {
		host_errf("FAIL: Empty UI screen table\n");
		screenshot_archive_clear_cache();
		return 1;
	}

	for (uint32_t loc_id = 0; loc_id < locale_count; loc_id++) {
		const struct ui_locale *locale = NULL;

		if (ui_get_locale_info(loc_id, &locale) != VB2_SUCCESS ||
		    !locale) {
			failed_cases++;
			total_cases++;
			host_errf("FAIL [locale/%u]: ui_get_locale_info failed\n",
				  loc_id);
			continue;
		}
		if (strcmp(locale_filter, "all") &&
		    strcmp(locale->code, locale_filter))
			continue;

		locales_checked++;
		if (!skip_ro_screens)
			validate_pass_for_locale(ctx, SCOPE_RO, "ro", locale,
						 all_screens, num_screens,
						 &total_cases, &failed_cases);
		validate_pass_for_locale(ctx, SCOPE_RW, "rw", locale,
					 all_screens, num_screens,
					 &total_cases, &failed_cases);
		if (!checked_battery) {
			validate_battery_states(ctx, UI_SCREEN_DEVELOPER_MODE,
						skip_ro_screens, &total_cases,
						&failed_cases);
			checked_battery = true;
		}
	}

	screenshot_archive_clear_cache();

	if (locales_checked == 0) {
		host_errf("FAIL: Locale '%s' not found in '%s/locales'\n",
			  locale_filter, ro_dir);
		return 1;
	}

	if (failed_cases > 0) {
		host_outf("FAIL: %u/%u case(s) failed across %u locale(s) "
			  "(ro=%s, detachable=%d, pp_keyboard=%d)\n",
			  failed_cases, total_cases, locales_checked,
			  skip_ro_screens ? "skip" : "check",
			  CONFIG(DETACHABLE),
			  CONFIG(PHYSICAL_PRESENCE_KEYBOARD));
		return 1;
	}

	host_outf("PASS: validated %u case(s) across %u locale(s) "
		  "(ro=%s, detachable=%d, pp_keyboard=%d)\n",
		  total_cases, locales_checked,
		  skip_ro_screens ? "skip" : "check",
		  CONFIG(DETACHABLE), CONFIG(PHYSICAL_PRESENCE_KEYBOARD));
	return 0;
}
