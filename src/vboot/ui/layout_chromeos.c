// SPDX-License-Identifier: GPL-2.0

#include <assert.h>
#include <libpayload.h>
#include <lp_vboot.h>

#include "vboot/ui.h"
#include "vboot/ui/layout.h"

static vb2_error_t draw_language_header_box(const char *file,
					    const struct ui_state *state,
					    int focused)
{
	int32_t x, y, y_center, w;
	const int reverse = state->locale->rtl;
	const int32_t box_width = UI_LANG_ICON_GLOBE_SIZE +
		UI_LANG_ICON_MARGIN_H * 2 + UI_LANG_TEXT_WIDTH +
		UI_LANG_ICON_ARROW_SIZE + UI_LANG_ICON_MARGIN_H;
	const int32_t box_height = UI_LANG_BOX_HEIGHT;
	const uint32_t flags = PIVOT_H_LEFT | PIVOT_V_CENTER;
	struct ui_bitmap bitmap;

	x = UI_MARGIN_H;
	y = UI_MARGIN_TOP + UI_LANG_MARGIN_TOP;
	y_center = y + box_height / 2;

	VB2_TRY(ui_draw_rounded_box(x, y, box_width, box_height,
				    &ui_color_lang_header_bg,
				    0, UI_LANG_BORDER_RADIUS, reverse));

	/* Draw globe */
	x += UI_LANG_ICON_MARGIN_H;
	w = UI_LANG_ICON_GLOBE_SIZE;
	VB2_TRY(ui_get_bitmap("ic_globe.bmp", NULL, 0, &bitmap));
	VB2_TRY(ui_draw_bitmap(&bitmap, x, y_center, w, w, flags, reverse));
	x += w + UI_LANG_ICON_MARGIN_H;

	/* Draw language text */
	VB2_TRY(ui_get_bitmap(file, NULL, 0, &bitmap));
	VB2_TRY(ui_draw_mapped_bitmap(&bitmap, x, y_center,
				      UI_SIZE_AUTO, UI_LANG_TEXT_HEIGHT,
				      &ui_color_lang_header_bg, &ui_color_fg,
				      flags, reverse));
	x += UI_LANG_TEXT_WIDTH;

	/* Draw dropdown arrow */
	w = UI_LANG_ICON_ARROW_SIZE;
	VB2_TRY(ui_get_bitmap("ic_dropdown.bmp", NULL, 0, &bitmap));
	VB2_TRY(ui_draw_bitmap(&bitmap, x, y_center, w, w, flags, reverse));

	if (!focused)
		return VB2_SUCCESS;

	/* Draw box border */
	x = UI_MARGIN_H;
	y = UI_MARGIN_TOP + UI_LANG_MARGIN_TOP;
	return ui_draw_rounded_box(x, y, box_width, box_height,
				   &ui_color_lang_header_border,
				   UI_LANG_BORDER_THICKNESS,
				   UI_LANG_BORDER_RADIUS, reverse);
}

vb2_error_t ui_draw_language_header(const struct ui_menu *menu,
				    const struct ui_state *state,
				    const struct ui_state *prev_state)
{
	int focused;
	const char *file;

	if (menu->num_items == 0 ||
	    menu->items[0].type != UI_MENU_ITEM_TYPE_LANGUAGE)
		return VB2_SUCCESS;

	focused = state->menu_state.focused_item == 0;
	if (!prev_state ||
	    prev_state->screen != state->screen ||
	    prev_state->locale != state->locale ||
	    prev_state->error_code != state->error_code ||
	    (prev_state->menu_state.focused_item == 0) != focused) {
		VB2_TRY(ui_get_item_file(&menu->items[0], state, &file));
		if (!file) {
			UI_ERROR("Language header item has no .file\n");
			return VB2_ERROR_UI_DRAW_FAILURE;
		}
		return draw_language_header_box(file, state, focused);
	}

	return VB2_SUCCESS;
}

static vb2_error_t draw_step_icons(const struct ui_state *state, int32_t y)
{
	struct ui_bitmap bitmap;
	const struct ui_screen_info *screen = state->screen;
	const int has_error = screen->step < 0;
	const int cur_step = screen->step >= 0 ? screen->step : -screen->step;
	const int num_steps = screen->num_steps;
	int step;
	int32_t x = UI_MARGIN_H;
	const int32_t y_center = y + UI_ICON_HEIGHT / 2;
	const int32_t icon_size = UI_STEP_ICON_HEIGHT;
	const int reverse = state->locale->rtl;
	const uint32_t flags = PIVOT_H_LEFT | PIVOT_V_CENTER;

	for (step = 1; step <= num_steps; step++) {
		if (has_error && step == cur_step)
			VB2_TRY(ui_get_bitmap("ic_error.bmp", NULL, 0,
					      &bitmap));
		else if (step < cur_step)
			VB2_TRY(ui_get_bitmap("ic_done.bmp", NULL, 0, &bitmap));
		else
			VB2_TRY(ui_get_step_icon_bitmap(step, step == cur_step,
							&bitmap));
		VB2_TRY(ui_draw_bitmap(&bitmap, x, y_center,
				       icon_size, icon_size, flags, reverse));
		x += icon_size;
		if (step == num_steps)
			break;

		/* Separator */
		x += UI_STEP_ICON_MARGIN_H;
		VB2_TRY(ui_draw_box(x, y_center,
				    UI_STEP_ICON_SEPARATOR_WIDTH, UI_SIZE_MIN,
				    &ui_color_border, reverse));
		x += UI_STEP_ICON_SEPARATOR_WIDTH + UI_STEP_ICON_MARGIN_H;
	}

	return VB2_SUCCESS;
}

vb2_error_t ui_draw_screen_icon(const struct ui_state *state, int32_t *y)
{
	const struct ui_screen_info *screen = state->screen;
	const int reverse = state->locale->rtl;
	const char *icon_file = NULL;
	struct ui_bitmap bitmap;

	switch (screen->icon) {
	case UI_ICON_TYPE_NONE:
	case UI_ICON_TYPE_CONSTRUCTION:
		return VB2_SUCCESS;
	case UI_ICON_TYPE_INFO:
		icon_file = "ic_info.bmp";
		break;
	case UI_ICON_TYPE_ERROR:
		icon_file = "ic_error.bmp";
		break;
	case UI_ICON_TYPE_DEV_MODE:
		icon_file = "ic_dev_mode.bmp";
		break;
	case UI_ICON_TYPE_RESTART:
		icon_file = "ic_restart.bmp";
		break;
	case UI_ICON_TYPE_STEP:
		VB2_TRY(draw_step_icons(state, *y));
		*y += UI_ICON_HEIGHT + UI_ICON_MARGIN_BOTTOM;
		return VB2_SUCCESS;
	default:
		UI_ERROR("Unknown icon type: %d\n", screen->icon);
		return VB2_ERROR_UI_DRAW_FAILURE;
	}

	VB2_TRY(ui_get_bitmap(icon_file, NULL, 0, &bitmap));
	VB2_TRY(ui_draw_bitmap(&bitmap, UI_MARGIN_H, *y, UI_SIZE_AUTO,
			       UI_ICON_HEIGHT, PIVOT_H_LEFT | PIVOT_V_TOP,
			       reverse));
	*y += UI_ICON_HEIGHT + UI_ICON_MARGIN_BOTTOM;

	return VB2_SUCCESS;
}

vb2_error_t ui_draw_error_box_icon(int32_t box_x, int32_t y, int reverse)
{
	struct ui_bitmap bitmap;

	VB2_TRY(ui_get_bitmap("ic_info.bmp", NULL, 0, &bitmap));
	return ui_draw_bitmap(&bitmap, box_x + UI_ERROR_BOX_PADDING, y,
			      UI_ERROR_BOX_ICON_HEIGHT,
			      UI_ERROR_BOX_ICON_HEIGHT,
			      PIVOT_H_LEFT | PIVOT_V_TOP, reverse);
}

vb2_error_t ui_get_footer_y(const char *locale_code, int32_t *y)
{
	*y = UI_SCALE - UI_MARGIN_BOTTOM - UI_FOOTER_HEIGHT;
	return VB2_SUCCESS;
}

vb2_error_t ui_draw_footer(const struct ui_state *state)
{
	const char *locale_code = state->locale->code;
	const int reverse = state->locale->rtl;
	const uint32_t flags = PIVOT_H_LEFT | PIVOT_V_TOP;
	const int32_t text_height = UI_FOOTER_TEXT_HEIGHT;
	int32_t x, y, vspacing;
	int32_t col2_width = 0, row_width;
	const int32_t w = UI_SIZE_AUTO;
	int32_t footer_y;
	const int32_t footer_height = UI_FOOTER_HEIGHT;
	const char *device = ui_get_device_name();
	struct ui_bitmap bitmap;

	VB2_TRY(ui_get_footer_y(locale_code, &footer_y));

	/* Column 1 */
	x = UI_MARGIN_H;
	y = footer_y;
	VB2_TRY(ui_get_bitmap("qr_rec.bmp", NULL, 0, &bitmap));
	VB2_TRY(ui_draw_bitmap(&bitmap, x, y, footer_height, footer_height,
			       flags, reverse));
	x += footer_height + UI_FOOTER_COL1_MARGIN_RIGHT;

	/* Column 2: 4 lines of text */
	y = footer_y;
	vspacing = footer_height - text_height * 4 -
		UI_FOOTER_COL2_LINE_SPACING * 2;
	VB2_TRY(ui_get_bitmap("device.bmp", locale_code, 0, &bitmap));
	VB2_TRY(ui_draw_bitmap(&bitmap, x, y, w, text_height, flags, reverse));
	VB2_TRY(ui_get_bitmap_width(&bitmap, text_height, &row_width));
	col2_width = MAX(col2_width, row_width);
	y += text_height + UI_FOOTER_COL2_LINE_SPACING;
	VB2_TRY(ui_draw_text(device, x, y, text_height,
			     &ui_color_bg, &ui_color_footer_fg,
			     flags, reverse));
	VB2_TRY(ui_get_text_width(device, text_height, &row_width));
	col2_width = MAX(col2_width, row_width);
	y += text_height + vspacing;
	VB2_TRY(ui_get_bitmap("help_center.bmp", locale_code, 0, &bitmap));
	VB2_TRY(ui_draw_bitmap(&bitmap, x, y, w, text_height, flags, reverse));
	VB2_TRY(ui_get_bitmap_width(&bitmap, text_height, &row_width));
	col2_width = MAX(col2_width, row_width);
	y += text_height + UI_FOOTER_COL2_LINE_SPACING;
	VB2_TRY(ui_get_bitmap("rec_url.bmp", NULL, 0, &bitmap));
	VB2_TRY(ui_draw_bitmap(&bitmap, x, y, w, text_height, flags, reverse));
	VB2_TRY(ui_get_bitmap_width(&bitmap, text_height, &row_width));
	col2_width = MAX(col2_width, row_width);
	x += col2_width + UI_FOOTER_COL2_MARGIN_RIGHT;

	/* Separator */
	VB2_TRY(ui_draw_box(x, footer_y, UI_SIZE_MIN, footer_height,
			    &ui_color_border, reverse));

	/*
	 * Column 3 contains:
	 * - Navigation instruction string 1 (possibly multi-line)
	 * - Navigation instruction string 2 (possibly multi-line)
	 * - Navigation icons (one line)
	 * vspacing is the space between 2 navigation strings, while
	 * para_spacing is the space before the icon line.
	 */
	int32_t icon_width;
	int32_t para_spacing;
	int32_t col3_num_lines0, col3_num_lines1;
	const int32_t icon_height = UI_FOOTER_COL3_ICON_HEIGHT;
	struct ui_bitmap col3_bitmap0, col3_bitmap1;
	VB2_TRY(ui_get_bitmap("navigate0.bmp", locale_code, 0, &col3_bitmap0));
	VB2_TRY(ui_get_bitmap("navigate1.bmp", locale_code, 0, &col3_bitmap1));
	col3_num_lines0 = ui_get_bitmap_num_lines(&col3_bitmap0);
	col3_num_lines1 = ui_get_bitmap_num_lines(&col3_bitmap1);
	x += UI_FOOTER_COL3_MARGIN_LEFT;
	y = footer_y;
	para_spacing = UI_FOOTER_COL3_PARA_SPACING;
	vspacing = footer_height -
		text_height * (col3_num_lines0 + col3_num_lines1) -
		icon_height - UI_FOOTER_COL3_PARA_SPACING;
	/* Not enough room for the vspacing; reduce the para_spacing */
	if (vspacing < 0) {
		para_spacing = MAX(para_spacing + vspacing -
				   UI_FOOTER_COL3_SPACING_MIN,
				   UI_FOOTER_COL3_SPACING_MIN);
		vspacing = UI_FOOTER_COL3_SPACING_MIN;
	}

	VB2_TRY(ui_draw_bitmap(&col3_bitmap0, x, y, w,
			       text_height * col3_num_lines0, flags, reverse));
	y += text_height * col3_num_lines0 + vspacing;

	VB2_TRY(ui_draw_bitmap(&col3_bitmap1, x, y, w,
			       text_height * col3_num_lines1, flags, reverse));
	y += text_height * col3_num_lines1 + para_spacing;

	static const char *const icon_files[] = {
		"nav-key_enter.bmp",
		"nav-key_up.bmp",
		"nav-key_down.bmp",
	};

	for (size_t i = 0; i < ARRAY_SIZE(icon_files); i++) {
		VB2_TRY(ui_get_bitmap(icon_files[i], NULL, 0, &bitmap));
		VB2_TRY(ui_draw_bitmap(&bitmap, x, y, w, icon_height,
				       flags, reverse));
		VB2_TRY(ui_get_bitmap_width(&bitmap, icon_height, &icon_width));
		x += icon_width + UI_FOOTER_COL3_ICON_SPACING;
	}

	return VB2_SUCCESS;
}

vb2_error_t ui_draw_navigation_bar(const struct ui_state *state, int32_t y)
{
	const int reverse = state->locale->rtl;
	const int32_t x = UI_MARGIN_H;
	const uint32_t flags = PIVOT_H_LEFT | PIVOT_V_TOP;
	const int32_t w = UI_SIZE_AUTO;
	struct ui_bitmap bitmap;
	const char *locale_code = state->locale->code;
	int32_t icon_width;
	const int32_t icon_height = UI_NAVIGATION_BAR_HEIGHT;
	const int32_t text_height = UI_BUTTON_TEXT_HEIGHT;
	const char *exit_file = state->test_state == UI_TEST_STATE_RUNNING ?
		"btn_cancel.bmp" : "btn_back.bmp";

	/* Clear navigation bar band in case tip labels change width */
	VB2_TRY(ui_draw_box(x, y, UI_SCALE - 2 * x, icon_height,
			    &ui_color_bg, reverse));

	const struct {
		const char *icon;
		const char *desc;
	} tips[] = {
		{ "nav-key_up.bmp", "btn_page_up.bmp" },
		{ "nav-key_down.bmp", "btn_page_down.bmp" },
		{ "nav-key_enter.bmp", exit_file },
	};

	for (size_t i = 0; i < ARRAY_SIZE(tips); i++) {
		int32_t nav_x = x + i * (UI_SCALE - 2 * x) / ARRAY_SIZE(tips);

		/* Draw icon */
		VB2_TRY(ui_get_bitmap(tips[i].icon, NULL, 0, &bitmap));
		VB2_TRY(ui_draw_bitmap(&bitmap, nav_x, y, w, icon_height, flags,
				       reverse));
		VB2_TRY(ui_get_bitmap_width(&bitmap, icon_height, &icon_width));

		/* Draw description */
		nav_x += icon_width + UI_NAVIGATION_BAR_ICON_SPACING;
		VB2_TRY(ui_get_bitmap(tips[i].desc, locale_code, 0, &bitmap));
		VB2_TRY(ui_draw_mapped_bitmap(
			&bitmap, nav_x, y + (icon_height - text_height) / 2,
			UI_SIZE_AUTO, text_height, &ui_color_bg, &ui_color_fg,
			flags, reverse));
	}

	return VB2_SUCCESS;
}

vb2_error_t ui_draw_fastboot_status(const struct ui_state *state,
				    const char *status_file,
				    const char *serial, int32_t *y)
{
	const char *locale_code = state->locale->code;
	const int reverse = state->locale->rtl;
	const int32_t x = UI_MARGIN_H;
	const int32_t max_width = UI_SCALE - UI_MARGIN_H - x;
	const uint32_t flags = PIVOT_H_LEFT | PIVOT_V_TOP;
	struct ui_bitmap bitmap;

	VB2_TRY(ui_draw_box(x, *y, max_width, UI_DESC_TEXT_HEIGHT,
			    &ui_color_bg, reverse));
	VB2_TRY(ui_get_bitmap(status_file, locale_code, 0, &bitmap));
	assert(ui_get_bitmap_num_lines(&bitmap) == 1);
	VB2_TRY(ui_draw_bitmap(&bitmap, x, *y, UI_SIZE_AUTO,
			       UI_DESC_TEXT_HEIGHT, flags, reverse));
	*y += UI_DESC_TEXT_HEIGHT + UI_DESC_TEXT_LINE_SPACING;

	/* Print line with fastboot serial */
	VB2_TRY(ui_draw_box(x, *y, max_width, UI_BOX_TEXT_HEIGHT,
			    &ui_color_bg, reverse));
	if (serial && *serial) {
		size_t serial_len;

		/* Truncate a long serial (e.g. a USB serial number) to fit. */
		VB2_TRY(ui_get_fitting_text_len(serial, UI_BOX_TEXT_HEIGHT,
						max_width, &serial_len));
		VB2_TRY(ui_draw_ntext(serial, serial_len, x, *y,
				      UI_BOX_TEXT_HEIGHT, &ui_color_bg,
				      &ui_color_fg, flags, reverse));
	}
	*y += UI_BOX_TEXT_HEIGHT + UI_BOX_TEXT_LINE_SPACING;

	return VB2_SUCCESS;
}

vb2_error_t ui_get_h1_button_width(const struct ui_menu_item *item,
				   const struct ui_state *state,
				   int32_t *button_width)
{
	const char *file;
	const char *locale_code = ui_get_item_locale_code(item, state);
	struct ui_bitmap bitmap;
	int32_t text_width;

	VB2_TRY(ui_get_item_file(item, state, &file));

	if (item->get_width) {
		VB2_TRY(item->get_width(state, &text_width));
	} else if (file) {
		VB2_TRY(ui_get_bitmap(file, locale_code, 0, &bitmap));
		VB2_TRY(ui_get_bitmap_width(&bitmap, UI_BUTTON_TEXT_HEIGHT,
					    &text_width));
	} else if (item->name) {
		VB2_TRY(ui_get_text_width(item->name, UI_BUTTON_TEXT_HEIGHT,
					  &text_width));
	} else {
		UI_ERROR("Menu item has no .file or .name\n");
		return VB2_ERROR_UI_DRAW_FAILURE;
	}

	*button_width = text_width + UI_BUTTON_TEXT_PADDING_H * 2;
	return VB2_SUCCESS;
}

vb2_error_t ui_draw_h1_button(const struct ui_menu_item *item,
			      const struct ui_state *state,
			      int32_t x, int32_t y,
			      int32_t width, int32_t height,
			      int focused)
{
	struct ui_bitmap bitmap;
	const int32_t x_center = x + width / 2;
	const int32_t y_center = y + height / 2;
	const uint32_t flags = PIVOT_H_CENTER | PIVOT_V_CENTER;
	const struct rgb_color *bg_color, *fg_color, *border_color;
	int32_t border_thickness;
	const char *file;
	const char *locale_code = ui_get_item_locale_code(item, state);
	const int reverse = state->locale->rtl;

	VB2_TRY(ui_get_item_file(item, state, &file));

	if (focused) {
		bg_color = &ui_color_button;
		fg_color = &ui_color_bg;
		border_color = &ui_color_button_focus_ring;
		border_thickness = UI_BUTTON_FOCUS_RING_THICKNESS;
	} else {
		bg_color = &ui_color_bg;
		fg_color = &ui_color_button;
		border_color = &ui_color_button_border;
		border_thickness = UI_BUTTON_BORDER_THICKNESS;
	}

	/* Clear button area */
	VB2_TRY(ui_draw_rounded_box(x, y, width, height, bg_color,
				    0, UI_BUTTON_BORDER_RADIUS, reverse));

	/* Draw button border */
	VB2_TRY(ui_draw_rounded_box(x, y, width, height, border_color,
				    border_thickness, UI_BUTTON_BORDER_RADIUS,
				    reverse));

	/* Draw button text */
	if (file) {
		VB2_TRY(ui_get_bitmap(file, locale_code, 0, &bitmap));
		return ui_draw_mapped_bitmap(&bitmap, x_center, y_center,
					     UI_SIZE_AUTO,
					     UI_BUTTON_TEXT_HEIGHT,
					     bg_color, fg_color,
					     flags, reverse);
	}
	if (item->name)
		return ui_draw_text(item->name, x_center, y_center,
				    UI_BUTTON_TEXT_HEIGHT, bg_color, fg_color,
				    flags, reverse);

	UI_ERROR("No button image filename or text\n");
	return VB2_ERROR_UI_DRAW_FAILURE;
}

static vb2_error_t ui_draw_h3_button(const struct ui_menu_item *item,
				     const struct ui_state *state,
				     int32_t x, int32_t y, int32_t height,
				     int focused)
{
	struct ui_bitmap bitmap;
	int32_t text_width, width;
	const int32_t x_base = x;
	const int32_t y_center = y + height / 2;
	const uint32_t flags = PIVOT_H_LEFT | PIVOT_V_CENTER;
	const char *arrow_file;
	const struct rgb_color *bg_color;
	const char *file;
	const char *locale_code = ui_get_item_locale_code(item, state);
	const int reverse = state->locale->rtl;

	VB2_TRY(ui_get_item_file(item, state, &file));
	if (!file) {
		UI_ERROR("H3 button has no .file\n");
		return VB2_ERROR_UI_DRAW_FAILURE;
	}

	bg_color = focused ? &ui_color_h3_button_bg : &ui_color_bg;

	/* Get button width */
	VB2_TRY(ui_get_bitmap(file, locale_code, 0, &bitmap));
	VB2_TRY(ui_get_bitmap_width(&bitmap, UI_BUTTON_TEXT_HEIGHT,
				    &text_width));
	width = UI_H3_BUTTON_PADDING_LEFT +
		UI_H3_BUTTON_ICON_SIZE + UI_H3_BUTTON_ICON_MARGIN_R +
		text_width + UI_H3_BUTTON_ARROW_MARGIN_H;
	if (!(item->flags & UI_MENU_ITEM_FLAG_NO_ARROW))
		width += UI_H3_BUTTON_ARROW_SIZE + UI_H3_BUTTON_ARROW_MARGIN_H;

	/* Clear button area */
	VB2_TRY(ui_draw_rounded_box(x_base, y, width, height,
				    bg_color, 0, UI_BUTTON_BORDER_RADIUS,
				    reverse));

	/* Draw button icon */
	x += UI_H3_BUTTON_PADDING_LEFT;
	if (item->icon_file) {
		VB2_TRY(ui_get_bitmap(item->icon_file, NULL, focused, &bitmap));
		VB2_TRY(ui_draw_bitmap(&bitmap, x, y_center,
				       UI_H3_BUTTON_ICON_SIZE,
				       UI_H3_BUTTON_ICON_SIZE,
				       flags, reverse));
	}
	x += UI_H3_BUTTON_ICON_SIZE + UI_H3_BUTTON_ICON_MARGIN_R;

	/* Draw button text */
	VB2_TRY(ui_get_bitmap(file, locale_code, 0, &bitmap));
	VB2_TRY(ui_draw_mapped_bitmap(&bitmap, x, y_center,
				      UI_SIZE_AUTO, UI_BUTTON_TEXT_HEIGHT,
				      bg_color, &ui_color_button,
				      flags, reverse));
	x += text_width;

	/* Draw arrow */
	x += UI_H3_BUTTON_ARROW_MARGIN_H;
	if (!(item->flags & UI_MENU_ITEM_FLAG_NO_ARROW)) {
		arrow_file = reverse ? "ic_dropleft.bmp" : "ic_dropright.bmp";
		VB2_TRY(ui_get_bitmap(arrow_file, NULL, focused, &bitmap));
		VB2_TRY(ui_draw_bitmap(&bitmap, x, y_center,
				       UI_H3_BUTTON_ARROW_SIZE,
				       UI_H3_BUTTON_ARROW_SIZE,
				       flags, reverse));
	}

	/* Draw button border */
	if (focused)
		VB2_TRY(ui_draw_rounded_box(x_base, y, width, height,
					    &ui_color_h3_button_border,
					    UI_H3_BUTTON_BORDER_THICKNESS,
					    UI_BUTTON_BORDER_RADIUS, reverse));

	return VB2_SUCCESS;
}

static vb2_error_t draw_language_select_menu(const struct ui_state *state,
					     const struct ui_menu *menu)
{
	uint32_t id;
	const int reverse = state->locale->rtl;
	uint32_t num_lang;
	uint32_t locale_id;
	int32_t x, x_begin, x_end, y, y_begin, y_end, y_center, menu_height;
	int32_t footer_y;
	uint32_t num_lang_per_page, target_pos, id_begin, id_end;
	int32_t box_width, box_height;
	const int32_t border_thickness = UI_LANG_MENU_BORDER_THICKNESS;
	const uint32_t flags = PIVOT_H_LEFT | PIVOT_V_CENTER;
	int focused;
	const char *file;
	const struct rgb_color *bg_color, *fg_color;
	struct ui_bitmap bitmap;

	num_lang = menu->num_items;
	if (num_lang == 0) {
		UI_ERROR("Locale count is 0\n");
		return VB2_ERROR_UI_INVALID_ARCHIVE;
	}

	x_begin = UI_MARGIN_H;
	x_end = UI_SCALE - UI_MARGIN_H;
	box_width = x_end - x_begin;
	box_height = UI_LANG_MENU_BOX_HEIGHT;

	VB2_TRY(ui_get_footer_y(state->locale->code, &footer_y));
	y_begin = UI_MARGIN_TOP + UI_LANG_MARGIN_TOP + UI_LANG_BOX_HEIGHT +
		UI_LANG_MENU_MARGIN_TOP;
	y_end = footer_y - UI_FOOTER_MARGIN_TOP;
	num_lang_per_page = (y_end - y_begin) / box_height;
	menu_height = box_height * MIN(num_lang_per_page, num_lang);

	/* Get current locale_id */
	locale_id = state->menu_state.focused_item;
	if (locale_id >= num_lang) {
		UI_WARN("focused_item (%u) exceeds number of locales (%u); "
			"falling back to locale 0\n",
			locale_id, num_lang);
		locale_id = 0;
	}

	/* Draw language dropdown header */
	VB2_TRY(ui_get_item_file(&menu->items[locale_id], state, &file));
	if (!file) {
		UI_ERROR("Language item #%u has no .file\n", locale_id);
		return VB2_ERROR_UI_DRAW_FAILURE;
	}
	VB2_TRY(draw_language_header_box(file, state, 1));

	/*
	 * Calculate the list of languages to display, from id_begin
	 * (inclusive) to id_end (exclusive). The focused one is placed at the
	 * center of the list if possible.
	 */
	target_pos = (num_lang_per_page - 1) / 2;
	if (num_lang <= num_lang_per_page || locale_id < target_pos) {
		id_begin = 0;
		id_end = MIN(num_lang_per_page, num_lang);
	} else if (locale_id > num_lang - num_lang_per_page + target_pos) {
		id_begin = num_lang - num_lang_per_page;
		id_end = num_lang;
	} else {
		id_begin = locale_id - target_pos;
		id_end = id_begin + num_lang_per_page;
	}

	/* Draw dropdown menu */
	x = x_begin + UI_LANG_ICON_GLOBE_SIZE + UI_LANG_ICON_MARGIN_H * 2;
	y = y_begin;
	for (id = id_begin; id < id_end; id++) {
		focused = id == locale_id;
		bg_color = focused ? &ui_color_button : &ui_color_lang_menu_bg;
		fg_color = focused ? &ui_color_lang_menu_bg : &ui_color_fg;
		/* Solid box */
		VB2_TRY(ui_draw_rounded_box(x_begin, y, box_width, box_height,
					    bg_color, 0, 0, reverse));
		/* Separator between languages */
		if (id > id_begin)
			VB2_TRY(ui_draw_h_line(x_begin, y, box_width,
					       border_thickness,
					       &ui_color_lang_menu_border));
		/* Text */
		y_center = y + box_height / 2;
		VB2_TRY(ui_get_item_file(&menu->items[id], state, &file));
		if (!file) {
			UI_ERROR("Language item #%u has no .file\n", id);
			return VB2_ERROR_UI_DRAW_FAILURE;
		}
		VB2_TRY(ui_get_bitmap(file, NULL, 0, &bitmap));
		VB2_TRY(ui_draw_mapped_bitmap(&bitmap, x, y_center,
					      UI_SIZE_AUTO,
					      UI_LANG_MENU_TEXT_HEIGHT,
					      bg_color, fg_color,
					      flags, reverse));
		y += box_height;
	}

	/* Draw outer borders */
	VB2_TRY(ui_draw_rounded_box(x_begin, y_begin, box_width, menu_height,
				    &ui_color_lang_menu_border,
				    border_thickness, 0, reverse));

	if (num_lang <= num_lang_per_page)
		return VB2_SUCCESS;

	/* Draw scrollbar outside the list container */
	return ui_draw_scrollbar(x_end, y_begin, menu_height, id_begin,
				 num_lang, num_lang_per_page,
				 &ui_color_scrollbar_track, reverse);
}

vb2_error_t ui_draw_menu_items(struct ui_context *ui,
			       const struct ui_menu *menu,
			       const struct ui_state *prev_state, int32_t y)
{
	const struct ui_state *state = ui->state;
	const struct ui_menu_state *ms = &state->menu_state;
	int32_t x;
	int32_t button_width = 0;

	if (state->screen->id == UI_SCREEN_LANGUAGE_SELECT)
		return draw_language_select_menu(state, menu);

	/* Compute uniform width across visible H1 buttons */
	for (size_t i = 0; i < menu->num_items; i++) {
		int32_t w;

		if (menu->items[i].type != UI_MENU_ITEM_TYPE_H1)
			continue;
		if (UI_GET_BIT(ms->hidden_item_mask, i))
			continue;
		VB2_TRY(ui_get_h1_button_width(&menu->items[i], state, &w));
		button_width = MAX(w, button_width);
	}

	/* H1 buttons */
	x = UI_MARGIN_H;
	for (size_t i = 0; i < menu->num_items; i++) {
		if (menu->items[i].type != UI_MENU_ITEM_TYPE_H1)
			continue;
		if (UI_GET_BIT(ms->hidden_item_mask, i))
			continue;
		VB2_TRY(ui_draw_h1_button(&menu->items[i], state, x, y,
					  button_width, UI_H1_BUTTON_HEIGHT,
					  ms->focused_item == i));
		y += UI_H1_BUTTON_HEIGHT + UI_BUTTON_MARGIN_V;
	}

	/* H3 buttons, anchored above the footer */
	int32_t footer_y;

	VB2_TRY(ui_get_footer_y(state->locale->code, &footer_y));
	x = UI_MARGIN_H - UI_H3_BUTTON_PADDING_LEFT;
	y = footer_y - UI_FOOTER_MARGIN_TOP - UI_H3_BUTTON_HEIGHT;
	for (size_t i = menu->num_items; i-- > 0;) {
		if (UI_GET_BIT(ms->hidden_item_mask, i))
			continue;
		if (menu->items[i].type != UI_MENU_ITEM_TYPE_H3)
			continue;
		VB2_TRY(ui_draw_h3_button(&menu->items[i], state, x, y,
					  UI_H3_BUTTON_HEIGHT,
					  ms->focused_item == i));
		y -= UI_H3_BUTTON_HEIGHT + UI_BUTTON_MARGIN_V;
	}

	return VB2_SUCCESS;
}
