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
#include <lp_vboot.h>

#include "base/vpd_util.h"
#include "boot/android_vpd.h"
#include "vboot/ui.h"
#include "vboot/ui/layout.h"

int32_t ui_get_text_block_height(const struct ui_bitmap *bitmap,
				 int32_t text_height,
				 int32_t line_height)
{
	return text_height * ui_get_bitmap_num_lines(bitmap) +
		line_height - text_height;
}

vb2_error_t ui_get_fitting_text_len(const char *text, int32_t height,
				    int32_t max_width, size_t *len)
{
	int32_t width = 0;
	size_t n;

	for (n = 0; text[n]; n++) {
		int32_t char_width;

		VB2_TRY(ui_get_ntext_width(&text[n], 1, height, &char_width));
		if (width + char_width > max_width)
			break;
		width += char_width;
	}

	*len = n;
	return VB2_SUCCESS;
}

static const char *get_device_from_vpd(void)
{
	static char device[ANDROID_VPD_MAX_BUFFER_SIZE];

	if (!vpd_gets(ANDROID_VPD_KEY_DEVICE, device, sizeof(device))) {
		printf("%s: VPD key %s not found\n", __func__,
		       ANDROID_VPD_KEY_DEVICE);
		return NULL;
	}

	return device;
}

static const char *get_device_from_hwid(void)
{
	static char hwid[VB2_GBB_HWID_MAX_SIZE] = {0};
	uint32_t hwid_size = sizeof(hwid);

	if (vb2api_gbb_read_hwid(vboot_get_context(), hwid, &hwid_size)) {
		printf("%s: Failed to read HWID\n", __func__);
		return NULL;
	}

	/* Truncate everything after the first whitespace. */
	char *p = strchr(hwid, ' ');
	if (p)
		*p = '\0';
	return hwid;
}

const char *ui_get_device_name(void)
{
	static const char *device;

	if (!device) {
		device = get_device_from_vpd();
		if (!device)
			device = get_device_from_hwid();
		if (!device)
			device = "NOT FOUND";
	}
	return device;
}

vb2_error_t ui_get_item_file(const struct ui_menu_item *item,
			     const struct ui_state *state,
			     const char **out_file)
{
	if (item->get_file) {
		*out_file = item->get_file(state);
		if (!*out_file) {
			UI_ERROR("Menu item <%s>: get_file() returned NULL\n",
				 item->name ? item->name : "unnamed");
			return VB2_ERROR_UI_DRAW_FAILURE;
		}
	} else {
		*out_file = item->file;
	}
	return VB2_SUCCESS;
}

const char *ui_get_item_locale_code(const struct ui_menu_item *item,
				    const struct ui_state *state)
{
	if (item->flags & UI_MENU_ITEM_FLAG_GENERIC_ARCHIVE)
		return NULL;
	return state->locale->code;
}

static vb2_error_t ui_draw_dev_signed_warning(void)
{
	struct vb2_context *ctx = vboot_get_context();

	/* Dev-mode boots everything anyway, this is only interesting in rec. */
	if (!(ctx->flags & VB2_CONTEXT_RECOVERY_MODE))
		return VB2_SUCCESS;
	if (!vb2api_is_developer_signed(ctx))
		return VB2_SUCCESS;

	/* Draw the warning above the language dropdown. */
	const int32_t x = UI_MARGIN_H;
	const int32_t y = (UI_MARGIN_TOP + UI_LANG_MARGIN_TOP) / 2;

	VB2_TRY(ui_draw_text("This firmware is developer-signed. "
			     "MP-signed recovery images will not work!",
			     x, y,
			     UI_BOX_TEXT_HEIGHT,
			     &ui_color_bg, &ui_color_fg,
			     PIVOT_H_LEFT | PIVOT_V_CENTER,
			     0));

	return VB2_SUCCESS;
}

int32_t ui_get_desc_height(const struct ui_bitmap *bitmap)
{
	return ui_get_text_block_height(bitmap, UI_DESC_TEXT_HEIGHT,
					UI_DESC_TEXT_LINE_HEIGHT);
}

vb2_error_t ui_draw_desc_bitmap(const struct ui_bitmap *bitmap, int32_t y,
				int reverse)
{
	const int32_t h =
		UI_DESC_TEXT_HEIGHT * ui_get_bitmap_num_lines(bitmap);

	return ui_draw_bitmap(bitmap, UI_MARGIN_H,
			      y + ui_get_desc_height(bitmap) / 2,
			      UI_SIZE_AUTO, h, PIVOT_H_LEFT | PIVOT_V_CENTER,
			      reverse);
}

vb2_error_t ui_draw_desc(const struct ui_desc *desc,
			 const struct ui_state *state,
			 int32_t *y)
{
	int i;
	struct ui_bitmap bitmap;
	const char *locale_code = state->locale->code;
	const int reverse = state->locale->rtl;

	for (i = 0; i < desc->count; i++) {
		if (i > 0)
			*y += UI_DESC_TEXT_LINE_SPACING;
		VB2_TRY(ui_get_bitmap(desc->files[i], locale_code, 0, &bitmap));
		VB2_TRY(ui_draw_desc_bitmap(&bitmap, *y, reverse));
		*y += ui_get_desc_height(&bitmap);
	}

	return VB2_SUCCESS;
}

static int count_lines(const char *str)
{
	const char *c = str;
	int num_lines;
	if (!str || *c == '\0')
		return 0;

	num_lines = 1;
	while (*c != '\0') {
		if (*c == '\n')
			num_lines++;
		c++;
	}
	return num_lines;
}

static vb2_error_t draw_textbox_background(int32_t x, int32_t y,
					   int32_t width, int32_t height)
{
	/* Clear printing area. */
	VB2_TRY(ui_draw_rounded_box(x, y, width, height, &ui_color_bg,
				    0, 0, 0));
	/* Draw the box. */
	if (CONFIG(UI_CHROMEOS_STYLE))
		return ui_draw_rounded_box(x, y, width, height, &ui_color_fg,
					   UI_BOX_BORDER_THICKNESS,
					   UI_BOX_RADIUS, 0);
	else
		return ui_draw_rounded_box(x, y, width, height,
					   &ui_color_textbox_bg,
					   0, UI_BOX_RADIUS, 0);
}

vb2_error_t ui_draw_textbox(const char *str, int32_t *y, int32_t min_lines,
			    int32_t min_height)
{
	vb2_error_t rv = VB2_SUCCESS;
	int32_t x;
	int32_t y_base = *y;
	int32_t text_height = UI_BOX_TEXT_HEIGHT;
	int32_t line_height = UI_BOX_TEXT_LINE_HEIGHT;
	int num_lines;
	int32_t max_content_height, content_width;
	int32_t box_width, box_height;
	char *buf, *end, *line, *ptr;

	/* Copy str to buf since strsep() will modify the string. */
	buf = strdup(str);
	if (!buf) {
		UI_ERROR("Failed to malloc string buffer\n");
		return VB2_ERROR_UI_MEMORY_ALLOC;
	}

	/*
	 * TODO(b/166741235): Replace <TAB> with 8 spaces instead of 1.
	 * This change should be done in log.c, and remove the following lines
	 * here.
	 */
	for (ptr = buf; *ptr != '\0'; ptr++)
		if (*ptr == '\t')
			*ptr = ' ';

	num_lines = MAX(count_lines(buf), min_lines);

	/* Simply ensure that the textbox won't exceed the screen. */
	max_content_height = UI_SCALE - *y - 2 * UI_BOX_PADDING_V;
	if (line_height * num_lines > max_content_height) {
		line_height = max_content_height / num_lines;
		text_height = UI_BOX_TEXT_HEIGHT * line_height /
			UI_BOX_TEXT_LINE_HEIGHT;
	}

	x = UI_MARGIN_H;
	box_width = UI_SCALE - UI_MARGIN_H * 2;
	content_width = box_width - UI_BOX_PADDING_H * 2;
	box_height = line_height * num_lines + UI_BOX_PADDING_V * 2;
	box_height = MAX(box_height, min_height);

	rv = draw_textbox_background(x, *y, box_width, box_height);
	if (rv) {
		free(buf);
		return rv;
	}

	x += UI_BOX_PADDING_H;
	*y += UI_BOX_PADDING_V;

	end = buf;
	while ((line = strsep(&end, "\n"))) {
		vb2_error_t line_rv;
		int32_t line_width;
		int32_t h = text_height;
		/* Ensure the text width is no more than box width */
		line_rv = ui_get_text_width(line, h, &line_width);
		if (line_rv) {
			/* Save the first error in rv */
			if (rv == VB2_SUCCESS)
				rv = line_rv;
			continue;
		}
		if (line_width > content_width)
			h = h * content_width / line_width;
		line_rv = ui_draw_text(line, x, *y + line_height / 2, h,
				       &ui_color_textbox_bg, &ui_color_fg,
				       PIVOT_H_LEFT | PIVOT_V_CENTER, 0);
		*y += line_height;
		/* Save the first error in rv */
		if (line_rv && rv == VB2_SUCCESS)
			rv = line_rv;
	}

	*y = y_base + box_height;
	free(buf);
	return rv;
}

static vb2_error_t ui_draw_auto_wrap_textbox(const char *str, size_t str_len,
					     int32_t *y, int32_t num_lines,
					     uint32_t chars_per_line,
					     int32_t min_height)
{
	vb2_error_t rv = VB2_SUCCESS;
	int32_t x;
	int32_t y_base = *y;
	int32_t text_height = UI_BOX_TEXT_HEIGHT;
	int32_t line_height = UI_BOX_TEXT_LINE_HEIGHT;
	int32_t max_content_height, content_width;
	int32_t box_width, box_height;
	const char *line;
	const char *end = str + str_len;

	/* Simply ensure that the textbox won't exceed the screen. */
	max_content_height = UI_SCALE - *y - 2 * UI_BOX_PADDING_V;
	if (line_height * num_lines > max_content_height) {
		line_height = max_content_height / num_lines;
		text_height = UI_BOX_TEXT_HEIGHT * line_height /
			UI_BOX_TEXT_LINE_HEIGHT;
	}

	x = UI_MARGIN_H;
	box_width = UI_SCALE - UI_MARGIN_H * 2;
	content_width = box_width - UI_BOX_PADDING_H * 2;
	box_height = line_height * num_lines + UI_BOX_PADDING_V * 2;
	box_height = MAX(box_height, min_height);

	VB2_TRY(draw_textbox_background(x, *y, box_width, box_height));

	x += UI_BOX_PADDING_H;
	*y += UI_BOX_PADDING_V;

	for (line = str; str < end && *str && num_lines;
	     line = str, num_lines--) {
		vb2_error_t line_rv;
		int32_t line_width;
		int32_t h = text_height;
		size_t n;
		for (n = 0; n < chars_per_line; n++, str++) {
			if (str >= end || *str == '\0')
				break;
			if (*str == '\n') {
				str++;
				break;
			}
		}
		if (n == chars_per_line && *str == '\n' && str < end)
			/* We will print this new line now, skip it */
			str++;

		/* Ensure the text width is no more than box width */
		line_rv = ui_get_ntext_width(line, n, h, &line_width);
		if (line_rv) {
			/* Save the first error in rv */
			if (rv == VB2_SUCCESS)
				rv = line_rv;
			continue;
		}
		if (line_width > content_width)
			h = h * content_width / line_width;
		line_rv = ui_draw_ntext(line, n, x, *y + line_height / 2, h,
					&ui_color_textbox_bg, &ui_color_fg,
					PIVOT_H_LEFT | PIVOT_V_CENTER, 0);
		*y += line_height;
		/* Save the first error in rv */
		if (line_rv && rv == VB2_SUCCESS)
			rv = line_rv;
	}

	*y = y_base + box_height;
	return rv;
}

vb2_error_t ui_get_textbox_chars_per_line(uint32_t *chars_per_line)
{
	int32_t char_width;

	VB2_TRY(ui_get_text_width("?", UI_BOX_TEXT_HEIGHT, &char_width));

	*chars_per_line = (UI_SCALE - UI_MARGIN_H * 2 - UI_BOX_PADDING_H * 2) /
			  char_width;

	return VB2_SUCCESS;
}

vb2_error_t ui_get_textbox_lines_per_page(int32_t y, uint32_t *lines_per_page)
{
	/* The textbox extends to the bottom margin of the screen. */
	const int32_t textbox_height = UI_SCALE - UI_BOX_MARGIN_BOTTOM - y;

	*lines_per_page = (textbox_height - UI_BOX_PADDING_V * 2) /
			  UI_BOX_TEXT_LINE_HEIGHT;

	return VB2_SUCCESS;
}

vb2_error_t ui_get_log_textbox_dimensions(enum ui_screen screen,
					  const char *locale_code,
					  uint32_t *lines_per_page,
					  uint32_t *chars_per_line)
{
	const struct ui_screen_info *screen_info;
	struct ui_bitmap bitmap;
	int32_t title_height;
	int32_t above_textbox_height;

	screen_info = ui_get_screen_info(screen);
	VB2_TRY(ui_get_bitmap(screen_info->title, locale_code, 0, &bitmap));

	/* Log screens use the full view layout. */
	title_height = ui_get_text_block_height(&bitmap, UI_TITLE_TEXT_HEIGHT,
						UI_TITLE_TEXT_LINE_HEIGHT);
	above_textbox_height = UI_MARGIN_TOP + UI_TITLE_MARGIN_TOP +
		title_height + UI_TITLE_MARGIN_BOTTOM;
	/* On Android, the navigation bar is above the textbox. */
	if (!CONFIG(UI_CHROMEOS_STYLE))
		above_textbox_height += UI_NAVIGATION_BAR_HEIGHT;

	VB2_TRY(ui_get_textbox_lines_per_page(above_textbox_height,
					      lines_per_page));

	return ui_get_textbox_chars_per_line(chars_per_line);
}

vb2_error_t ui_draw_textbox_with_scrollbar(const char *str, size_t n,
					   const struct ui_state *state,
					   int32_t *y,
					   int32_t first_item,
					   size_t total_items,
					   size_t items_per_page,
					   bool wrap_lines)
{
	uint32_t lines_per_page;
	uint32_t chars_per_line;
	const int32_t y_base = *y;
	const int32_t box_height = UI_SCALE - UI_BOX_MARGIN_BOTTOM - y_base;
	int32_t scrollbar_y, scrollbar_height;
	const int32_t log_box_width = UI_SCALE - UI_MARGIN_H * 2;

	VB2_TRY(ui_get_textbox_lines_per_page(*y, &lines_per_page));
	VB2_TRY(ui_get_textbox_chars_per_line(&chars_per_line));
	if (wrap_lines)
		VB2_TRY(ui_draw_auto_wrap_textbox(str, n, y, lines_per_page,
						  chars_per_line, box_height));
	else
		VB2_TRY(ui_draw_textbox(str, y, lines_per_page, box_height));

	/* Align the scrollbar track with the textbox. */
	scrollbar_y = y_base;
	scrollbar_height = box_height;

	/* No scrollbar if there is only one page. Clear any previous scrollbar. */
	if (total_items <= items_per_page) {
		const int32_t scrollbar_x = UI_MARGIN_H + log_box_width +
					    UI_SCROLLBAR_MARGIN_LEFT;
		return ui_draw_box(scrollbar_x, scrollbar_y, UI_SCROLLBAR_WIDTH,
				   scrollbar_height, &ui_color_bg, 0);
	}

	return ui_draw_scrollbar(UI_MARGIN_H + log_box_width, scrollbar_y,
				 scrollbar_height, first_item, total_items,
				 items_per_page, &ui_color_textbox_bg, 0);
}

vb2_error_t ui_draw_log_textbox(const char *str, const struct ui_state *state,
				int32_t *y)
{
	return ui_draw_textbox_with_scrollbar(
		str, 0, state, y, state->current_page,
		state->log.impl.static_log.page_count, 1, false);
}

vb2_error_t ui_draw_scrollbar(int32_t begin_x, int32_t begin_y, int32_t total_h,
			      int32_t first_item_index, size_t items_count,
			      size_t items_per_page,
			      const struct rgb_color *track_color, int reverse)
{
	int32_t h, y, movable_height;
	if (items_count <= 1)
		return VB2_SUCCESS;

	if (first_item_index + items_per_page > items_count) {
		UI_WARN("Scrollbar first_item_index + items_count > "
			"items_per_page (%d + %zu > %zu), change "
			"first_item_idx to items_count - items_per_page (%zu)\n",
			first_item_index, items_count, items_per_page,
			items_count - items_per_page);
		first_item_index = items_count - items_per_page;
	}

	/*
	 * Make sure the height of the scrollbar won't be too small. If total_h
	 * is less than or equal to UI_SCROLLBAR_MIN_HEIGHT, the movable_height
	 * will be 0, and the following code will draw a full scrollbar which
	 * can't be moved.
	 */
	h = MIN(MAX(total_h * items_per_page / items_count,
		    UI_SCROLLBAR_MIN_HEIGHT),
		total_h);
	movable_height = total_h - h;
	y = begin_y +
	    movable_height * first_item_index / (items_count - items_per_page);

	const int32_t scrollbar_x = begin_x + UI_SCROLLBAR_MARGIN_LEFT;

	/* Draw background track */
	VB2_TRY(ui_draw_rounded_box(scrollbar_x, begin_y, UI_SCROLLBAR_WIDTH,
				    total_h, track_color, 0,
				    UI_SCROLLBAR_CORNER_RADIUS, reverse));
	/* Draw scrollbar thumb */
	VB2_TRY(ui_draw_rounded_box(scrollbar_x, y, UI_SCROLLBAR_WIDTH, h,
				    &ui_color_scrollbar, 0,
				    UI_SCROLLBAR_CORNER_RADIUS, reverse));

	return VB2_SUCCESS;
}

vb2_error_t ui_draw_error_box(const char *file, const char *url_file,
			      const struct ui_state *state)
{
	struct ui_bitmap text_bitmap, url_bitmap;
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

	VB2_TRY(ui_get_bitmap(file, locale_code, 0, &text_bitmap));
	text_h = UI_ERROR_BOX_TEXT_HEIGHT *
		ui_get_bitmap_num_lines(&text_bitmap);
	if (url_file) {
		VB2_TRY(ui_get_bitmap(url_file, NULL, 0, &url_bitmap));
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

	/* Icon */
	y = box_y + UI_ERROR_BOX_PADDING;
	VB2_TRY(ui_draw_error_box_icon(box_x, y, reverse));
	y += UI_ERROR_BOX_ICON_HEIGHT + UI_ERROR_BOX_ICON_MARGIN_BOTTOM;

	/* Body text */
	x = box_x + UI_ERROR_BOX_PADDING;
	y += text_leading / 2;
	VB2_TRY(ui_draw_bitmap(&text_bitmap, x, y, UI_SIZE_AUTO, text_h,
			       flags, reverse));
	y += text_h;
	if (url_file)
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
				  button_width, UI_H1_BUTTON_HEIGHT, 1));

	return VB2_SUCCESS;
}

vb2_error_t ui_draw_default(struct ui_context *ui,
			    const struct ui_state *prev_state)
{
	const struct ui_state *state = ui->state;
	const struct ui_screen_info *screen = state->screen;
	const struct ui_menu *menu = ui_get_menu(ui);
	const bool closing_sub_menu = prev_state &&
				      prev_state->is_sub_menu_active &&
				      !state->is_sub_menu_active;
	const bool has_lang_dropdown =
		menu->num_items > 0 &&
		menu->items[0].type == UI_MENU_ITEM_TYPE_LANGUAGE;

	const char *locale_code = state->locale->code;
	const int reverse = state->locale->rtl;
	int32_t x, y;
	const int32_t w = UI_SIZE_AUTO;
	int32_t h;
	struct ui_bitmap bitmap;

	if (!prev_state ||
	    prev_state->locale != state->locale ||
	    prev_state->error_code != state->error_code) {
		/*
		 * Clear the whole screen if previous drawing failed, if there
		 * is no previous screen, or if locale changed.
		 */
		clear_screen(&ui_color_bg);
	} else if (prev_state->screen != state->screen) {
		if (prev_state->screen->is_fullview || screen->is_fullview) {
			/*
			 * The screens with is_fullview property use different
			 * layout.
			 */
			clear_screen(&ui_color_bg);
		} else {
			/* Clear everything above the footer for new screen. */
			int32_t footer_y;

			VB2_TRY(ui_get_footer_y(locale_code, &footer_y));
			VB2_TRY(ui_draw_box(0, 0, UI_SCALE, footer_y,
					    &ui_color_bg, 0));
		}
	} else if (closing_sub_menu) {
		/*
		 * Clear everything below the language dropdown header. The
		 * sub-menu only expands downwards and may overlap
		 * with H3 buttons and the footer, while the language
		 * dropdown at the top remains untouched and does not need to
		 * be redrawn.
		 */
		const int32_t clear_y = UI_MARGIN_TOP + UI_LANG_MARGIN_TOP +
			UI_LANG_BOX_HEIGHT;
		VB2_TRY(ui_draw_box(0, clear_y, UI_SCALE, UI_SCALE - clear_y,
				    &ui_color_bg, 0));
	}

	/* Warning if we are in recovery and using dev signed keys. */
	if (!screen->is_fullview && screen->id != UI_SCREEN_LANGUAGE_SELECT)
		VB2_TRY(ui_draw_dev_signed_warning());

	/*
	 * Battery icon. Always draw it, because the screen may be redrawn only
	 * for a battery status change, which is not tracked in the state. The
	 * icon is optional (for example, with an old bmpblk without the battery
	 * icons), so ignore the error.
	 */
	if (!CONFIG(UI_CHROMEOS_STYLE) && ui_draw_battery(&ui->battery))
		UI_WARN("Drawing battery icon failed\n");

	/* Language dropdown header */
	VB2_TRY(ui_draw_language_header(menu, state, prev_state));

	/*
	 * Draw the footer if previous screen doesn't have a footer, or if
	 * locale changed, or if a sub-menu was closed.
	 */
	if (!screen->no_footer &&
	    (!prev_state ||
	     prev_state->screen->no_footer ||
	     prev_state->locale != state->locale ||
	     prev_state->error_code != state->error_code ||
	     closing_sub_menu))
		VB2_TRY(ui_draw_footer(state));

	x = UI_MARGIN_H;
	y = UI_MARGIN_TOP;
	if (has_lang_dropdown)
		y += UI_LANG_MARGIN_TOP + UI_LANG_BOX_HEIGHT +
			UI_LANG_MARGIN_BOTTOM;

	/* Screen icon */
	VB2_TRY(ui_draw_screen_icon(state, &y));

	/* Title */
	if (screen->title) {
		y += UI_TITLE_MARGIN_TOP;
		VB2_TRY(ui_get_bitmap(screen->title, locale_code, 0, &bitmap));
		h = ui_get_text_block_height(&bitmap, UI_TITLE_TEXT_HEIGHT,
					     UI_TITLE_TEXT_LINE_HEIGHT);
		VB2_TRY(ui_draw_bitmap(&bitmap, x, y + h / 2, w,
				       UI_TITLE_TEXT_HEIGHT *
				       ui_get_bitmap_num_lines(&bitmap),
				       PIVOT_H_LEFT | PIVOT_V_CENTER, reverse));
		y += h + UI_TITLE_MARGIN_BOTTOM;
	}

	/* Navigation bar for Android */
	if (!CONFIG(UI_CHROMEOS_STYLE) && screen->is_fullview) {
		VB2_TRY(ui_draw_navigation_bar(state, y));
		y += UI_NAVIGATION_BAR_HEIGHT;
	}

	/* Description */
	if (screen->draw_desc) {
		VB2_TRY(screen->draw_desc(ui, prev_state, &y));
		y += UI_DESC_MARGIN_BOTTOM;
	} else if (screen->desc.count > 0) {
		VB2_TRY(ui_draw_desc(&screen->desc, state, &y));
		y += UI_DESC_MARGIN_BOTTOM;
	}

	/* Menu buttons */
	if (screen->draw_menu_items)
		VB2_TRY(screen->draw_menu_items(ui, prev_state));
	else
		VB2_TRY(ui_draw_menu_items(ui, menu, prev_state, y));

	/* Navigation bar for ChromeOS */
	if (CONFIG(UI_CHROMEOS_STYLE) && screen->is_fullview) {
		const int32_t nav_y = UI_SCALE -
			(UI_BOX_MARGIN_BOTTOM + UI_NAVIGATION_BAR_HEIGHT) / 2;
		VB2_TRY(ui_draw_navigation_bar(state, nav_y));
	}

	return VB2_SUCCESS;
}
