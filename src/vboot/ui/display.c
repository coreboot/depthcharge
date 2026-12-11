// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright 2020 Google LLC
 *
 * See file CREDITS for list of people who contributed to this
 * project.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but without any warranty; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#include <libpayload.h>
#include <stdbool.h>
#include <vb2_api.h>

#include "drivers/ec/cros/ec.h"
#include "drivers/video/display.h"
#include "vboot/ui.h"

enum ui_error_url {
	UI_ERROR_URL_NONE = 0,
	UI_ERROR_URL_DEV,
	UI_ERROR_URL_OEM_LOCK,
	UI_ERROR_URL_DEV_BLOCKED,
};

struct ui_error_message {
	/* File name of error strings. */
	const char *file;
	/* Whether to show dev mode URL below the error strings. */
	enum ui_error_url url;
	/* Fallback message */
	const char *mesg;
};

#define DEV_URL		"goo.gle/mydevice_developer"
#define OEM_LOCK_URL	"goo.gle/mydevice_oem_unlock"
#define DEV_BLOCKED_URL	"goo.gle/mydevice_laptop_blocked"

static const char *const ui_error_url_bmp[] = {
	[UI_ERROR_URL_DEV] = "dev_mode_url.bmp",
	[UI_ERROR_URL_OEM_LOCK] = "oem_lock_url.bmp",
	[UI_ERROR_URL_DEV_BLOCKED] = "dev_blocked_url.bmp",
};

static const struct ui_error_message errors[] = {
	[UI_ERROR_NBR_BOOT_FAILED] = {
		.file = "error_internet_recovery.bmp",
		.mesg = "Internet recovery partition corrupted or missing.\n"
			"Use a USB drive or SD card (if available) instead.",
	},
	[UI_ERROR_DEV_MODE_ALREADY_ENABLED] = {
		.file = "error_dev_mode_enabled.bmp",
		.mesg = "Bootloader is already unlocked",
	},
	[UI_ERROR_UNTRUSTED_CONFIRMATION] = {
		.file = "error_untrusted_confirm.bmp",
		.mesg = "You cannot use an external keyboard to unlock the\n"
			"bootloader. Use:\n"
			"* Laptop: built-in keyboard\n"
			"* Tablet: Power button",
	},
	[UI_ERROR_TO_NORM_NOT_ALLOWED] = {
		.file = "error_to_norm_not_allowed.bmp",
		.mesg = "Returning to secure mode disallowed by GBB flags",
	},
	[UI_ERROR_DEV_BOOT_NOT_ALLOWED] = {
		.file = "error_dev_boot_not_allowed.bmp",
		.url = UI_ERROR_URL_DEV_BLOCKED,
		.mesg = "Booting with an unlocked bootloader is not allowed.\n"
			"Learn more at: " DEV_BLOCKED_URL,
	},
	[UI_ERROR_INTERNAL_BOOT_FAILED] = {
		.file = "error_int_boot_failed.bmp",
		.mesg = "Something went wrong booting from the internal disk.\n"
			"For details, go to Advanced options > Firmware log.",
	},
	[UI_ERROR_EXTERNAL_BOOT_DISABLED] = {
		.file = "error_ext_boot_disabled.bmp",
		.url = UI_ERROR_URL_DEV,
		.mesg = "Booting from an external drive is disabled. Learn\n"
			"more at: " DEV_URL,
	},
	[UI_ERROR_ALTFW_DISABLED] = {
		.file = "error_alt_boot_disabled.bmp",
		.url = UI_ERROR_URL_DEV,
		.mesg = "Alternate bootloaders are disabled. Learn more at:\n"
			DEV_URL,
	},
	[UI_ERROR_ALTFW_EMPTY] = {
		.file = "error_no_alt_bootloader.bmp",
		.url = UI_ERROR_URL_DEV,
		.mesg = "Could not find an alternate bootloader. To learn how\n"
			"to install one, visit: " DEV_URL,
	},
	[UI_ERROR_ALTFW_FAILED] = {
		.file = "error_alt_boot_failed.bmp",
		.mesg = "Something went wrong launching the alternate\n"
			"bootloader. View firmware log for details.",
	},
	[UI_ERROR_DEBUG_LOG] = {
		.file = "error_debug_info.bmp",
		.mesg = "Could not get debug info",
	},
	[UI_ERROR_FIRMWARE_LOG] = {
		.file = "error_firmware_log.bmp",
		.mesg = "Could not get firmware log",
	},
	[UI_ERROR_DIAGNOSTICS] = {
		.file = "error_diagnostics.bmp",
		.mesg = "Could not get diagnostic information",
	},
	[UI_ERROR_DEV_MODE_OEM_LOCK] = {
		.file = "error_dev_mode_oem_lock.bmp",
		.url = UI_ERROR_URL_OEM_LOCK,
		.mesg = "Booting with an unlocked bootloader is disabled.\n"
			"To enable it, reboot to the OS and enable\n"
			"OEM unlocking in Developer options. Learn more at:\n"
			OEM_LOCK_URL,
	},
};

_Static_assert(ARRAY_SIZE(errors) == UI_ERROR_COUNT,
	       "errors[] must be extended when enum ui_error grows");

static vb2_error_t init_screen(void)
{
	static int initialized = 0;
	if (initialized)
		return VB2_SUCCESS;

	/* Make sure framebuffer is initialized before turning display on. */
	clear_screen(&ui_color_black);
	if (display_init())
		return VB2_ERROR_UI_DISPLAY_INIT;

	enable_graphics_buffer();
	backlight_update(true);

	initialized = 1;
	return VB2_SUCCESS;
}

static vb2_error_t show_error_box(const struct ui_error_message *error,
				  const struct ui_state *state)
{
	struct ui_bitmap icon_bitmap, text_bitmap, url_bitmap;
	int32_t x, y;
	int32_t box_h, text_h, url_h = 0;
	int32_t button_width;
	const uint32_t flags = PIVOT_H_LEFT | PIVOT_V_TOP;
	const int reverse = state->locale->rtl;
	const char *locale_code = state->locale->code;
	const int32_t box_x = (UI_SCALE - UI_ERROR_BOX_WIDTH) / 2;
	int32_t box_y;
	/* Leading of the text block, split evenly above and below the text */
	const int32_t text_leading = UI_ERROR_BOX_TEXT_LINE_HEIGHT -
		UI_ERROR_BOX_TEXT_HEIGHT;

	if (!error->file) {
		UI_ERROR("Missing bitmap for UI error code: %#x\n",
			 state->error_code);
		return VB2_ERROR_INVALID_PARAMETER;
	}

	VB2_TRY(ui_get_bitmap("ic_error.bmp", NULL, 0, &icon_bitmap));
	VB2_TRY(ui_get_bitmap(error->file, locale_code, 0, &text_bitmap));
	text_h = UI_ERROR_BOX_TEXT_HEIGHT *
		ui_get_bitmap_num_lines(&text_bitmap);
	if (error->url != UI_ERROR_URL_NONE) {
		VB2_TRY(ui_get_bitmap(ui_error_url_bmp[error->url], NULL, 0,
				      &url_bitmap));
		url_h = UI_ERROR_BOX_TEXT_HEIGHT *
			ui_get_bitmap_num_lines(&url_bitmap);
	}

	box_h = UI_ERROR_BOX_PADDING +
		UI_ERROR_BOX_ICON_HEIGHT + UI_ERROR_BOX_ICON_MARGIN_BOTTOM +
		text_h + url_h + text_leading +
		UI_ERROR_BOX_TEXT_MARGIN_BOTTOM +
		UI_H1_BUTTON_HEIGHT + UI_ERROR_BOX_PADDING;

	/* Center the box on the screen */
	box_y = (UI_SCALE - box_h) / 2;
	VB2_TRY(ui_draw_rounded_box(box_x, box_y, UI_ERROR_BOX_WIDTH, box_h,
				    &ui_color_error_box, 0,
				    UI_ERROR_BOX_RADIUS, reverse));

	/* Icon, horizontally centered */
	y = box_y + UI_ERROR_BOX_PADDING;
	VB2_TRY(ui_draw_mapped_bitmap(&icon_bitmap, UI_SCALE / 2, y,
				      UI_ERROR_BOX_ICON_HEIGHT,
				      UI_ERROR_BOX_ICON_HEIGHT,
				      &ui_color_error_box, &ui_color_icon,
				      PIVOT_H_CENTER | PIVOT_V_TOP, reverse));
	y += UI_ERROR_BOX_ICON_HEIGHT + UI_ERROR_BOX_ICON_MARGIN_BOTTOM;

	/* Body text */
	x = box_x + UI_ERROR_BOX_PADDING;
	y += text_leading / 2;
	VB2_TRY(ui_draw_bitmap(&text_bitmap, x, y, UI_SIZE_AUTO, text_h,
			       flags, reverse));
	y += text_h;
	if (error->url != UI_ERROR_URL_NONE)
		VB2_TRY(ui_draw_bitmap(&url_bitmap, x, y, UI_SIZE_AUTO, url_h,
				       flags, reverse));

	/*
	 * "Back" button, right-aligned. Since it is the only button in the
	 * box, it is always focused.
	 */
	const struct ui_menu_item back_item = {
		.file = "btn_back.bmp",
	};
	VB2_TRY(ui_get_h1_button_width(&back_item, state, &button_width));
	/* x and y are top-left corner of the button */
	x = box_x + UI_ERROR_BOX_WIDTH - UI_ERROR_BOX_PADDING - button_width;
	y = box_y + box_h - UI_ERROR_BOX_PADDING - UI_H1_BUTTON_HEIGHT;
	VB2_TRY(ui_draw_h1_button(&back_item, state, x, y,
				  UI_H1_BUTTON_HEIGHT, 1));

	return VB2_SUCCESS;
}

static const struct rgb_color colors[] = {
	[0x0] = { 0xff, 0xc0, 0xcb },	/* pink */
	[0x1] = { 0xff, 0x00, 0x00 },	/* red */
	[0x2] = { 0xff, 0xa5, 0x00 },	/* orange */
	[0x3] = { 0xff, 0xff, 0x00 },	/* yellow */
	[0x4] = { 0xa5, 0x2a, 0x2a },	/* brown */
	[0x5] = { 0x80, 0x00, 0x00 },	/* maroon */
	[0x6] = { 0x80, 0x80, 0x00 },	/* olive */
	[0x7] = { 0x00, 0xff, 0x00 },	/* lime */
	[0x8] = { 0x90, 0xee, 0x90 },	/* light green */
	[0x9] = { 0x00, 0x80, 0x00 },	/* green */
	[0xa] = { 0x00, 0xff, 0xff },	/* cyan */
	[0xb] = { 0x00, 0x80, 0x80 },	/* teal */
	[0xc] = { 0x00, 0x00, 0xff },	/* blue */
	[0xd] = { 0x00, 0x00, 0x80 },	/* navy */
	[0xe] = { 0xff, 0x00, 0xff },	/* magenta */
	[0xf] = { 0x80, 0x00, 0x80 },	/* purple */
};

/*
 * When we don't know how much of the drawing failed, draw colored stripes as a
 * fallback so the screen can be identified in a pinch. Place the stripes at the
 * very top of the screen to avoid covering up anything that was drawn
 * successfully.
 */
static void draw_fallback_stripes(enum ui_screen screen,
				  uint32_t focused_item)
{
	int i, shift;
	int32_t x, y;
	const int32_t h = UI_FALLBACK_STRIPE_HEIGHT;
	uint32_t digit;

	/* stripe 1: reference color bar */
	y = 0;
	x = 0;
	for (i = 0; i < ARRAY_SIZE(colors); i++) {
		ui_draw_box(x, y, h, h, &colors[i], 0);
		x += h;
	}

	/* stripe 2: screen id in hex encoding */
	y += h;
	x = 0;
	for (shift = 3; shift >= 0; shift--) {  // Only display 4 digits
		digit = (screen >> (shift * 4)) & 0xf;
		ui_draw_box(x, y, h, h, &colors[digit], 0);
		x += h;
	}

	/* stripe 3: focused_item by position */
	y += h;
	ui_draw_box(0, y, h * ARRAY_SIZE(colors), h, &colors[0xd], 0);
	if (focused_item >= ARRAY_SIZE(colors))
		return;
	x = h * focused_item;
	ui_draw_box(x, y, h, h, &colors[0x0], 0);
}

static enum ui_menu_item_id get_focused_menu_item_id(
	const struct ui_menu_state *ms)
{
	if (!ms->menu || ms->focused_item >= ms->menu->num_items)
		return UI_MENU_ITEM_NONE;

	return ms->menu->items[ms->focused_item].id;
}

vb2_error_t ui_display(struct ui_context *ui,
		       const struct ui_state *prev_state)
{
	vb2_error_t rv;
	const struct ui_state *state = ui->state;
	const struct ui_menu_state *ms = &state->menu_state;
	UI_INFO("screen=%#x, locale=%u, focused_item=%u, hidden_item_mask=%#x, "
		"timer_disabled=%d, current_page=%u, error=%#x\n",
		state->screen->id, ui->state->locale->id, ms->focused_item,
		ms->hidden_item_mask, state->timer_disabled,
		state->current_page, state->error_code);

	const struct ui_screen_info *screen = state->screen;

	/*
	 * Tell the EC about our state...ignore errors since some ECs won't
	 * support this.
	 */
	if (CONFIG(DRIVER_EC_CROS)) {
		enum ui_menu_item_id menu_item_id =
			get_focused_menu_item_id(&state->menu_state);
		enum ui_menu_item_id sub_menu_id = UI_MENU_ITEM_NONE;

		if (state->is_sub_menu_active) {
			sub_menu_id = menu_item_id;
			if (!state->sub_menu_state.trigger_focused)
				menu_item_id = get_focused_menu_item_id(
					&state->sub_menu_state);
		}

		const uint32_t words[] = {
			state->screen->id,
			menu_item_id,
			sub_menu_id,
			state->error_code,
		};
		cros_ec_set_ap_fw_state(words, ARRAY_SIZE(words));
	}

	VB2_TRY(init_screen());

	/*
	 * Dim the screen.  Basically, if we're going to show a
	 * dialog, we need to dim the background colors so it's not so
	 * distracting.
	 */
	if (state->error_code != UI_ERROR_NONE)
		set_blend(&ui_color_black, ALPHA(60));

	if (screen->draw)
		rv = screen->draw(ui, prev_state);
	else
		rv = ui_draw_default(ui, prev_state);

	if (rv) {
		int32_t y = UI_FALLBACK_BOX_MARGIN_TOP;

		UI_ERROR("Drawing screen %#x failed: %#x\n", screen->id, rv);
		/* Print fallback message if drawing failed. */
		if (screen->mesg)
			ui_draw_textbox(screen->mesg, &y, 1, 0);
		/* Also draw colored stripes */
		draw_fallback_stripes(screen->id, ms->focused_item);
	}
	/* Disable screen dimming. */
	if (state->error_code != UI_ERROR_NONE)
		clear_blend();
	/*
	 * If there's an error message to be printed, print it out.
	 * If we're already printing out a fallback message, give it
	 * priority and don't show the error box. Also, print out the
	 * error message to the AP console.
	 */
	if (rv == VB2_SUCCESS && state->error_code != UI_ERROR_NONE) {
		if ((size_t)state->error_code >= ARRAY_SIZE(errors)) {
			UI_ERROR("Invalid UI error code: %#x\n",
				 state->error_code);
			rv = VB2_ERROR_INVALID_PARAMETER;
		} else {
			const struct ui_error_message *error =
				&errors[state->error_code];

			rv = show_error_box(error, state);
			if (rv)
				UI_ERROR("Drawing error box %#x failed: %#x\n",
					 state->error_code, rv);
			if (error->mesg)
				UI_WARN("%s\n", error->mesg);
		}
	}

	flush_graphics_buffer();

	return rv;
}

int ui_display_clear(void)
{
	disable_graphics_buffer();
	return clear_screen(&ui_color_black);
}
