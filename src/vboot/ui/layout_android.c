// SPDX-License-Identifier: GPL-2.0

#include <assert.h>
#include <libpayload.h>
#include <lp_vboot.h>

#include "vboot/ui.h"
#include "vboot/ui/layout.h"

/* Keys for navigating the menu */
enum nav_key {
	NAV_KEY_UP,
	NAV_KEY_DOWN,
	NAV_KEY_SELECT,
};

/* Keycap of a navigation key */
struct keycap {
	/* Generic bitmap filename of the icon or the text label. */
	const char *file;
	/* Whether the bitmap is a text label instead of an icon. */
	bool is_text;
};

/*
 * Keycaps of the navigation keys, indexed by enum nav_key. On detachables, the
 * volume buttons and the power button are used for navigation instead of the
 * arrow keys and the Enter key.
 */
static const struct keycap keyboard_keycaps[] = {
	[NAV_KEY_UP] = { .file = "ic_arrow_up.bmp" },
	[NAV_KEY_DOWN] = { .file = "ic_arrow_down.bmp" },
	[NAV_KEY_SELECT] = { .file = "key_enter.bmp", .is_text = true },
};

static const struct keycap detachable_keycaps[] = {
	[NAV_KEY_UP] = { .file = "ic_volume_up.bmp" },
	[NAV_KEY_DOWN] = { .file = "ic_volume_down.bmp" },
	[NAV_KEY_SELECT] = { .file = "ic_power_settings_new.bmp" },
};

static const struct keycap *get_keycap(enum nav_key key)
{
	if (CONFIG(DETACHABLE))
		return &detachable_keycaps[key];
	return &keyboard_keycaps[key];
}

static vb2_error_t get_keycap_size(enum nav_key key, int32_t *width,
				   int32_t *height)
{
	const struct keycap *keycap = get_keycap(key);
	struct ui_bitmap bitmap;

	if (!keycap->is_text) {
		*width = UI_KEYCAP_SIZE;
		*height = UI_KEYCAP_SIZE;
		return VB2_SUCCESS;
	}

	VB2_TRY(ui_get_bitmap(keycap->file, NULL, 0, &bitmap));
	VB2_TRY(ui_get_bitmap_width(&bitmap, UI_KEYCAP_TEXT_HEIGHT, width));
	*width += UI_KEYCAP_PADDING_H * 2;
	*height = UI_KEYCAP_TEXT_BOX_HEIGHT;
	return VB2_SUCCESS;
}

static vb2_error_t draw_keycap(enum nav_key key, int32_t x, int32_t y_center,
			       int reverse)
{
	const struct keycap *keycap = get_keycap(key);
	struct ui_bitmap bitmap;
	int32_t width, height;

	VB2_TRY(get_keycap_size(key, &width, &height));
	VB2_TRY(ui_draw_rounded_box(x, y_center - height / 2, width, height,
				    &ui_color_border,
				    UI_KEYCAP_BORDER_THICKNESS,
				    UI_KEYCAP_BORDER_RADIUS, reverse));
	VB2_TRY(ui_get_bitmap(keycap->file, NULL, 0, &bitmap));
	if (keycap->is_text)
		return ui_draw_mapped_bitmap(&bitmap, x + UI_KEYCAP_PADDING_H,
					     y_center, UI_SIZE_AUTO,
					     UI_KEYCAP_TEXT_HEIGHT,
					     &ui_color_bg, &ui_color_keycap_fg,
					     PIVOT_H_LEFT | PIVOT_V_CENTER,
					     reverse);
	return ui_draw_mapped_bitmap(&bitmap, x + width / 2, y_center,
				     UI_KEYCAP_ICON_SIZE, UI_KEYCAP_ICON_SIZE,
				     &ui_color_bg, &ui_color_keycap_fg,
				     PIVOT_H_CENTER | PIVOT_V_CENTER, reverse);
}

static int32_t get_footer_text_block_height(const struct ui_bitmap *bitmap)
{
	return ui_get_text_block_height(bitmap, UI_FOOTER_TEXT_HEIGHT,
					UI_FOOTER_TEXT_LINE_HEIGHT);
}

static vb2_error_t draw_footer_text(const struct ui_bitmap *bitmap,
				    int32_t x, int32_t y_center, int reverse)
{
	const int32_t h =
		UI_FOOTER_TEXT_HEIGHT * ui_get_bitmap_num_lines(bitmap);

	return ui_draw_bitmap(bitmap, x, y_center, UI_SIZE_AUTO, h,
			      PIVOT_H_LEFT | PIVOT_V_CENTER, reverse);
}

static int32_t get_footer_row_height(int32_t keycap_height,
				     const struct ui_bitmap *bitmap)
{
	return MAX(keycap_height, get_footer_text_block_height(bitmap)) +
		UI_FOOTER_ROW_PADDING_V * 2;
}

static vb2_error_t get_footer_left_height(const char *locale_code,
					  int32_t *height)
{
	struct ui_bitmap bitmap;
	int32_t keycap_width, keycap1_height, keycap2_height;
	int32_t row1_height, row2_height;

	VB2_TRY(ui_get_bitmap("navigate0.bmp", locale_code, 0, &bitmap));
	VB2_TRY(get_keycap_size(NAV_KEY_DOWN, &keycap_width,
				&keycap1_height));
	row1_height = get_footer_row_height(keycap1_height, &bitmap);
	VB2_TRY(ui_get_bitmap("navigate1.bmp", locale_code, 0, &bitmap));
	VB2_TRY(get_keycap_size(NAV_KEY_SELECT, &keycap_width,
				&keycap2_height));
	row2_height = get_footer_row_height(keycap2_height, &bitmap);

	*height = MAX(row1_height + row2_height,
		      keycap1_height + keycap2_height +
		      UI_FOOTER_ROW_PADDING_V * 4 + UI_FOOTER_ROW_SPACING);
	return VB2_SUCCESS;
}

/* Bitmaps of the column headers of the footer */
static const char *const footer_left_header = "navigate_header.bmp";
static const char *const footer_right_header = "more_details_header.bmp";

static vb2_error_t get_footer_header_height(const char *locale_code,
					    int32_t *height)
{
	struct ui_bitmap bitmap;
	int32_t left_height, right_height;

	VB2_TRY(ui_get_bitmap(footer_left_header, locale_code, 0, &bitmap));
	left_height = get_footer_text_block_height(&bitmap);
	VB2_TRY(ui_get_bitmap(footer_right_header, locale_code, 0, &bitmap));
	right_height = get_footer_text_block_height(&bitmap);
	*height = MAX(left_height, right_height);
	return VB2_SUCCESS;
}

vb2_error_t ui_get_footer_y(const char *locale_code, int32_t *y)
{
	struct ui_bitmap bitmap;
	int32_t header_height, left_height, right_height;

	/* Column headers */
	VB2_TRY(get_footer_header_height(locale_code, &header_height));

	/* Left column: keyboard navigation instructions */
	VB2_TRY(get_footer_left_height(locale_code, &left_height));

	/* Right column: QR code, device name and help center URL */
	VB2_TRY(ui_get_bitmap("device.bmp", locale_code, 0, &bitmap));
	right_height = get_footer_text_block_height(&bitmap) +
		UI_FOOTER_TEXT_LINE_HEIGHT + UI_FOOTER_PARA_SPACING;
	VB2_TRY(ui_get_bitmap("help_center.bmp", locale_code, 0, &bitmap));
	right_height += get_footer_text_block_height(&bitmap) +
		UI_FOOTER_TEXT_LINE_HEIGHT;
	right_height = MAX(right_height, UI_FOOTER_QR_BOX_SIZE);

	*y = UI_SCALE - UI_FOOTER_PADDING_BOTTOM -
		MAX(UI_FOOTER_LEFT_HEADER_MARGIN_BOTTOM + left_height,
		    UI_FOOTER_RIGHT_HEADER_MARGIN_BOTTOM + right_height) -
		header_height - UI_FOOTER_PADDING_TOP -
		UI_FOOTER_DIVIDER_THICKNESS;
	return VB2_SUCCESS;
}

vb2_error_t ui_draw_footer(const struct ui_state *state)
{
	const char *locale_code = state->locale->code;
	const int reverse = state->locale->rtl;
	const int32_t line_height = UI_FOOTER_TEXT_LINE_HEIGHT;
	int32_t footer_y, content_y;
	int32_t x, y, h, row_height, y_center, keycap_width, keycap_height;
	const char *device = ui_get_device_name();
	struct ui_bitmap bitmap;

	VB2_TRY(ui_get_footer_y(locale_code, &footer_y));
	content_y = footer_y + UI_FOOTER_DIVIDER_THICKNESS +
		UI_FOOTER_PADDING_TOP;

	/* Divider */
	VB2_TRY(ui_draw_box(UI_MARGIN_H, footer_y, UI_SCALE - UI_MARGIN_H * 2,
			    UI_FOOTER_DIVIDER_THICKNESS, &ui_color_border,
			    reverse));

	/*
	 * Column headers. The content of both columns starts below the taller
	 * header.
	 */
	VB2_TRY(ui_get_bitmap(footer_left_header, locale_code, 0, &bitmap));
	h = get_footer_text_block_height(&bitmap);
	VB2_TRY(draw_footer_text(&bitmap, UI_MARGIN_H, content_y + h / 2,
				 reverse));
	VB2_TRY(ui_get_bitmap(footer_right_header, locale_code, 0, &bitmap));
	h = get_footer_text_block_height(&bitmap);
	VB2_TRY(draw_footer_text(&bitmap,
				 UI_SCALE / 2 + UI_FOOTER_COL_PADDING_INNER,
				 content_y + h / 2, reverse));
	VB2_TRY(get_footer_header_height(locale_code, &h));
	content_y += h;

	/* Left column: keyboard navigation instructions */
	x = UI_MARGIN_H;
	y = content_y + UI_FOOTER_LEFT_HEADER_MARGIN_BOTTOM;

	/* Row 1: down and up keys, aligned to the top of the footer */
	VB2_TRY(ui_get_bitmap("navigate0.bmp", locale_code, 0, &bitmap));
	VB2_TRY(get_keycap_size(NAV_KEY_DOWN, &keycap_width, &keycap_height));
	row_height = get_footer_row_height(keycap_height, &bitmap);
	y_center = y + row_height / 2;
	VB2_TRY(draw_keycap(NAV_KEY_DOWN, x, y_center, reverse));
	x += keycap_width + UI_KEYCAP_SPACING;
	VB2_TRY(draw_keycap(NAV_KEY_UP, x, y_center, reverse));
	x += keycap_width + UI_KEYCAP_MARGIN_R;
	VB2_TRY(draw_footer_text(&bitmap, x, y_center, reverse));

	/*
	 * Row 2: select key, aligned to the bottom of the footer, so that both
	 * columns end at the same line.
	 */
	x = UI_MARGIN_H;
	VB2_TRY(ui_get_bitmap("navigate1.bmp", locale_code, 0, &bitmap));
	VB2_TRY(get_keycap_size(NAV_KEY_SELECT, &keycap_width,
				&keycap_height));
	row_height = get_footer_row_height(keycap_height, &bitmap);
	y = UI_SCALE - UI_FOOTER_PADDING_BOTTOM - row_height;
	y_center = y + row_height / 2;
	VB2_TRY(draw_keycap(NAV_KEY_SELECT, x, y_center, reverse));
	x += keycap_width + UI_KEYCAP_MARGIN_R;
	VB2_TRY(draw_footer_text(&bitmap, x, y_center, reverse));

	/* Right column: QR code, device name and help center URL */
	x = UI_SCALE / 2 + UI_FOOTER_COL_PADDING_INNER;
	y = content_y + UI_FOOTER_RIGHT_HEADER_MARGIN_BOTTOM;

	/*
	 * The QR code bitmap is white on black, without the quiet zone.
	 * Recolor it, and use the padding of the box as the quiet zone.
	 */
	const int32_t box_size = UI_FOOTER_QR_BOX_SIZE;
	const int32_t qr_size = box_size - UI_FOOTER_QR_BOX_PADDING * 2;
	VB2_TRY(ui_draw_rounded_box(x, y, box_size, box_size, &ui_color_qr_bg,
				    0, UI_FOOTER_QR_BOX_RADIUS, reverse));
	VB2_TRY(ui_get_bitmap("qr_rec.bmp", NULL, 0, &bitmap));
	VB2_TRY(ui_draw_mapped_bitmap(&bitmap, x + UI_FOOTER_QR_BOX_PADDING,
				      y + UI_FOOTER_QR_BOX_PADDING,
				      qr_size, qr_size,
				      &ui_color_qr_bg, &ui_color_qr_fg,
				      PIVOT_H_LEFT | PIVOT_V_TOP, reverse));
	x += box_size + UI_FOOTER_QR_BOX_MARGIN_R;

	/* Device name */
	VB2_TRY(ui_get_bitmap("device.bmp", locale_code, 0, &bitmap));
	h = get_footer_text_block_height(&bitmap);
	VB2_TRY(draw_footer_text(&bitmap, x, y + h / 2, reverse));
	y += h;
	VB2_TRY(ui_draw_text(device, x, y + line_height / 2,
			     UI_FOOTER_TEXT_HEIGHT,
			     &ui_color_bg, &ui_color_footer_fg,
			     PIVOT_H_LEFT | PIVOT_V_CENTER, reverse));
	y += line_height + UI_FOOTER_PARA_SPACING;

	/* Help center URL */
	VB2_TRY(ui_get_bitmap("help_center.bmp", locale_code, 0, &bitmap));
	h = get_footer_text_block_height(&bitmap);
	VB2_TRY(draw_footer_text(&bitmap, x, y + h / 2, reverse));
	y += h;
	VB2_TRY(ui_get_bitmap("rec_url.bmp", NULL, 0, &bitmap));
	VB2_TRY(draw_footer_text(&bitmap, x, y + line_height / 2, reverse));

	return VB2_SUCCESS;
}

/*
 * Navigation tips in the navigation bar of the full view layout. Each tip
 * consists of one or two keycaps, followed by a text.
 */
static const struct {
	enum nav_key keys[2];
	int num_keys;
	const char *file;
} navigation_tips[] = {
	{ { NAV_KEY_DOWN, NAV_KEY_UP }, 2, "page_down_up.bmp" },
	{ { NAV_KEY_SELECT }, 1, "exit_view.bmp" },
};

static const char *get_navigation_tip_file(const struct ui_state *state,
					   int i)
{
	if (navigation_tips[i].keys[0] == NAV_KEY_SELECT &&
	    state->test_state == UI_TEST_STATE_RUNNING)
		return "btn_cancel.bmp";
	return navigation_tips[i].file;
}

static vb2_error_t get_navigation_tip_keycaps_width(int i, int32_t *width)
{
	int32_t keycap_width, keycap_height;

	*width = 0;
	for (int j = 0; j < navigation_tips[i].num_keys; j++) {
		if (j > 0)
			*width += UI_KEYCAP_SPACING;
		VB2_TRY(get_keycap_size(navigation_tips[i].keys[j],
					&keycap_width, &keycap_height));
		*width += keycap_width;
	}
	return VB2_SUCCESS;
}

static vb2_error_t get_navigation_bar_width(const struct ui_state *state,
					    int32_t *width)
{
	const char *locale_code = state->locale->code;
	struct ui_bitmap bitmap;
	int32_t keycaps_width, text_width;

	*width = 0;
	for (int i = 0; i < ARRAY_SIZE(navigation_tips); i++) {
		if (i > 0)
			*width += UI_NAVIGATION_BAR_ITEM_SPACING;
		VB2_TRY(get_navigation_tip_keycaps_width(i, &keycaps_width));
		VB2_TRY(ui_get_bitmap(get_navigation_tip_file(state, i),
				      locale_code, 0, &bitmap));
		VB2_TRY(ui_get_bitmap_width(&bitmap, UI_BUTTON_TEXT_HEIGHT,
					    &text_width));
		*width += keycaps_width + UI_KEYCAP_MARGIN_R + text_width;
	}

	return VB2_SUCCESS;
}

vb2_error_t ui_draw_navigation_bar(const struct ui_state *state, int32_t y)
{
	const char *locale_code = state->locale->code;
	const int reverse = state->locale->rtl;
	const int32_t y_center = y + UI_NAVIGATION_BAR_HEIGHT / 2;
	const int32_t text_height = UI_BUTTON_TEXT_HEIGHT;
	int32_t x = UI_MARGIN_H;
	int32_t keycap_width, keycap_height, text_width;
	struct ui_bitmap bitmap;

	for (int i = 0; i < ARRAY_SIZE(navigation_tips); i++) {
		if (i > 0)
			x += UI_NAVIGATION_BAR_ITEM_SPACING;
		for (int j = 0; j < navigation_tips[i].num_keys; j++) {
			const enum nav_key key = navigation_tips[i].keys[j];

			if (j > 0)
				x += UI_KEYCAP_SPACING;
			VB2_TRY(get_keycap_size(key, &keycap_width,
						&keycap_height));
			VB2_TRY(draw_keycap(key, x, y_center, reverse));
			x += keycap_width;
		}
		x += UI_KEYCAP_MARGIN_R;
		VB2_TRY(ui_get_bitmap(get_navigation_tip_file(state, i),
				      locale_code, 0, &bitmap));
		VB2_TRY(ui_draw_mapped_bitmap(&bitmap, x, y_center,
					      UI_SIZE_AUTO, text_height,
					      &ui_color_bg, &ui_color_fg,
					      PIVOT_H_LEFT | PIVOT_V_CENTER,
					      reverse));
		VB2_TRY(ui_get_bitmap_width(&bitmap, text_height, &text_width));
		x += text_width;
	}

	/* Clear the rest of the bar, in case the previous tips were wider. */
	VB2_TRY(ui_draw_box(x, y, UI_SCALE - UI_MARGIN_H - x,
			    UI_NAVIGATION_BAR_HEIGHT, &ui_color_bg, reverse));

	return VB2_SUCCESS;
}

vb2_error_t ui_draw_fastboot_status(const struct ui_state *state,
				    const char *status_file,
				    const char *serial, int32_t *y)
{
	const char *locale_code = state->locale->code;
	const int reverse = state->locale->rtl;
	const uint32_t flags = PIVOT_H_LEFT | PIVOT_V_CENTER;
	/* The navigation bar is right above the textbox. */
	const int32_t nav_y = *y - UI_NAVIGATION_BAR_HEIGHT;
	const int32_t y_center = nav_y + UI_NAVIGATION_BAR_HEIGHT / 2;
	int32_t x, nav_width;
	struct ui_bitmap bitmap;

	/*
	 * Print the connection status on the right of the navigation bar. If
	 * there is a fastboot serial, print it below the status, so that the
	 * two lines fit in the remaining width. Both lines are vertically
	 * centered in the navigation bar together.
	 */
	VB2_TRY(get_navigation_bar_width(state, &nav_width));
	x = UI_MARGIN_H + nav_width + UI_NAVIGATION_BAR_ITEM_SPACING;
	VB2_TRY(ui_draw_box(x, nav_y, UI_SCALE - UI_MARGIN_H - x,
			    UI_NAVIGATION_BAR_HEIGHT, &ui_color_bg, reverse));
	VB2_TRY(ui_get_bitmap(status_file, locale_code, 0, &bitmap));
	assert(ui_get_bitmap_num_lines(&bitmap) == 1);

	if (serial && *serial) {
		const int32_t line_height = UI_NAVIGATION_BAR_TEXT_LINE_HEIGHT;
		size_t serial_len;

		/* Truncate a long serial (e.g. a USB serial number) to fit. */
		VB2_TRY(ui_get_fitting_text_len(serial, UI_BUTTON_TEXT_HEIGHT,
						UI_SCALE - UI_MARGIN_H - x,
						&serial_len));
		VB2_TRY(ui_draw_bitmap(&bitmap, x, y_center - line_height / 2,
				       UI_SIZE_AUTO, UI_BUTTON_TEXT_HEIGHT,
				       flags, reverse));
		return ui_draw_ntext(serial, serial_len, x,
				     y_center + line_height / 2,
				     UI_BUTTON_TEXT_HEIGHT, &ui_color_bg,
				     &ui_color_fg, flags, reverse);
	}

	return ui_draw_bitmap(&bitmap, x, y_center, UI_SIZE_AUTO,
			      UI_BUTTON_TEXT_HEIGHT, flags, reverse);
}

vb2_error_t ui_draw_screen_icon(const struct ui_state *state, int32_t *y)
{
	const struct ui_screen_info *screen = state->screen;
	const int reverse = state->locale->rtl;
	const char *icon_file;
	struct ui_bitmap bitmap;

	switch (screen->icon) {
	case UI_ICON_TYPE_CONSTRUCTION:
		icon_file = "ic_construction.bmp";
		break;
	case UI_ICON_TYPE_NONE:
	case UI_ICON_TYPE_INFO:
	case UI_ICON_TYPE_ERROR:
	case UI_ICON_TYPE_DEV_MODE:
	case UI_ICON_TYPE_RESTART:
	case UI_ICON_TYPE_STEP:
		return VB2_SUCCESS;
	default:
		UI_ERROR("Unknown icon type: %d\n", screen->icon);
		return VB2_ERROR_UI_DRAW_FAILURE;
	}

	VB2_TRY(ui_get_bitmap(icon_file, NULL, 0, &bitmap));
	VB2_TRY(ui_draw_mapped_bitmap(
		&bitmap,
		UI_MARGIN_H + UI_ICON_BOX_SIZE / 2,
		*y + UI_ICON_MARGIN_V + UI_ICON_BOX_SIZE / 2,
		UI_ICON_HEIGHT, UI_ICON_HEIGHT,
		&ui_color_bg, &ui_color_icon,
		PIVOT_H_CENTER | PIVOT_V_CENTER, reverse));
	*y += UI_ICON_MARGIN_V * 2 + UI_ICON_BOX_SIZE;

	return VB2_SUCCESS;
}

vb2_error_t ui_draw_error_box_icon(int32_t box_x, int32_t y, int reverse)
{
	struct ui_bitmap bitmap;

	VB2_TRY(ui_get_bitmap("ic_error.bmp", NULL, 0, &bitmap));
	return ui_draw_mapped_bitmap(&bitmap, UI_SCALE / 2, y,
				     UI_ERROR_BOX_ICON_HEIGHT,
				     UI_ERROR_BOX_ICON_HEIGHT,
				     &ui_color_error_box, &ui_color_icon,
				     PIVOT_H_CENTER | PIVOT_V_TOP, reverse);
}

static bool is_menu_item_focused(const struct ui_state *state,
				 size_t item_index)
{
	if (!state || state->menu_state.focused_item != item_index)
		return false;

	if (state->is_sub_menu_active)
		return state->sub_menu_state.trigger_focused;

	return true;
}

static bool is_dropdown_expanded(const struct ui_state *state,
				 size_t item_index)
{
	return state && state->is_sub_menu_active &&
	       state->menu_state.focused_item == item_index;
}

static vb2_error_t draw_focus_ring(int32_t x, int32_t y,
				   int32_t width, int32_t height, int reverse)
{
	const uint32_t radius = height / 2;
	const uint32_t t = UI_BUTTON_FOCUS_RING_THICKNESS;

	VB2_TRY(ui_draw_rounded_box(x, y, width, height,
				    &ui_color_button_focus_ring, t,
				    radius, reverse));
	return ui_draw_rounded_box(x + t, y + t,
				   width - t * 2, height - t * 2,
				   &ui_color_bg, t,
				   radius - t, reverse);
}

vb2_error_t ui_get_h1_button_width(const struct ui_menu_item *item,
				   const struct ui_state *state,
				   int32_t *button_width)
{
	const char *file;
	struct ui_bitmap bitmap;
	int32_t text_width;

	VB2_TRY(ui_get_item_file(item, state, &file));
	if (item->get_width) {
		VB2_TRY(item->get_width(state, &text_width));
	} else if (file) {
		VB2_TRY(ui_get_bitmap(file, state->locale->code, 0, &bitmap));
		VB2_TRY(ui_get_bitmap_width(&bitmap, UI_BUTTON_TEXT_HEIGHT,
					    &text_width));
	} else if (item->name) {
		VB2_TRY(ui_get_text_width(item->name, UI_BUTTON_TEXT_HEIGHT,
					  &text_width));
	} else {
		UI_ERROR("Menu item: no .file or .name\n");
		return VB2_ERROR_UI_DRAW_FAILURE;
	}

	*button_width = text_width + UI_BUTTON_PADDING_H * 2;
	return VB2_SUCCESS;
}

vb2_error_t ui_draw_h1_button(const struct ui_menu_item *item,
			      const struct ui_state *state,
			      int32_t x, int32_t y,
			      int32_t width, int32_t height,
			      int focused)
{
	struct ui_bitmap bitmap;
	const uint32_t flags = PIVOT_H_CENTER | PIVOT_V_CENTER;
	const struct rgb_color *bg_color = &ui_color_button;
	const struct rgb_color *fg_color = &ui_color_button_fg;
	const char *file;
	const char *locale_code = state->locale->code;
	const int reverse = state->locale->rtl;

	VB2_TRY(ui_get_item_file(item, state, &file));
	const int32_t x_center = x + width / 2;
	const int32_t y_center = y + height / 2;

	/* Fill pill button area */
	VB2_TRY(ui_draw_rounded_box(x, y, width, height, bg_color,
				    0, height / 2, reverse));

	if (focused)
		VB2_TRY(draw_focus_ring(x, y, width, height, reverse));

	/* Draw button text */
	if (file) {
		VB2_TRY(ui_get_bitmap(file, locale_code, 0, &bitmap));
		VB2_TRY(ui_draw_mapped_bitmap(&bitmap, x_center, y_center,
					      UI_SIZE_AUTO,
					      UI_BUTTON_TEXT_HEIGHT,
					      bg_color, fg_color,
					      flags, reverse));
	} else if (item->name) {
		VB2_TRY(ui_draw_text(item->name, x_center, y_center,
				     UI_BUTTON_TEXT_HEIGHT,
				     bg_color, fg_color,
				     flags, reverse));
	} else {
		UI_ERROR("No button image filename or text\n");
		return VB2_ERROR_UI_DRAW_FAILURE;
	}

	return VB2_SUCCESS;
}

static vb2_error_t ui_draw_h2_dropdown(const struct ui_menu_item *item,
				       const struct ui_state *state,
				       int32_t x, int32_t y, int32_t height,
				       int focused, int expanded)
{
	struct ui_bitmap bitmap;
	int32_t text_width, width;
	const int32_t x_base = x;
	const int32_t y_center = y + height / 2;
	const uint32_t flags = PIVOT_H_LEFT | PIVOT_V_CENTER;
	const char *file;
	const char *locale_code = ui_get_item_locale_code(item, state);
	const int reverse = state->locale->rtl;

	VB2_TRY(ui_get_item_file(item, state, &file));
	if (!file) {
		UI_ERROR("No dropdown image filename\n");
		return VB2_ERROR_UI_DRAW_FAILURE;
	}

	/* Calculate text width */
	VB2_TRY(ui_get_bitmap(file, locale_code, 0, &bitmap));
	VB2_TRY(ui_get_bitmap_width(&bitmap, UI_BUTTON_TEXT_HEIGHT,
				    &text_width));

	width = UI_BUTTON_PADDING_H + text_width +
		UI_DROPDOWN_ARROW_MARGIN_H + UI_DROPDOWN_ARROW_SIZE +
		UI_BUTTON_PADDING_H;
	if (item->icon_file)
		width += UI_DROPDOWN_ICON_SIZE + UI_DROPDOWN_ARROW_MARGIN_H;
	if (item->type == UI_MENU_ITEM_TYPE_LANGUAGE)
		width = MAX(width, UI_LANG_BUTTON_MIN_WIDTH);

	const struct rgb_color *bg_color = &ui_color_h2_button_bg;
	const struct rgb_color *fg_color = &ui_color_h2_button_fg;

	/* Fill pill button area */
	VB2_TRY(ui_draw_rounded_box(x_base, y, width, height,
				    bg_color, 0,
				    height / 2, reverse));

	x += UI_BUTTON_PADDING_H;

	/* Draw optional icon */
	if (item->icon_file) {
		int32_t icon_size = UI_DROPDOWN_ICON_SIZE;
		struct ui_bitmap icon_bmp;
		VB2_TRY(ui_get_bitmap(item->icon_file, NULL, 0, &icon_bmp));
		VB2_TRY(ui_draw_mapped_bitmap(&icon_bmp, x, y_center,
					      icon_size, icon_size,
					      bg_color, fg_color,
					      flags, reverse));
		x += icon_size + UI_DROPDOWN_ARROW_MARGIN_H;
	}

	/* Draw button text */
	VB2_TRY(ui_draw_mapped_bitmap(&bitmap, x, y_center,
				      UI_SIZE_AUTO,
				      UI_BUTTON_TEXT_HEIGHT,
				      bg_color,
				      fg_color,
				      flags, reverse));

	/* Draw dropdown arrow */
	x = x_base + width - UI_BUTTON_PADDING_H - UI_DROPDOWN_ARROW_SIZE;
	file = expanded ? "ic_arrow_up.bmp" : "ic_arrow_down.bmp";
	VB2_TRY(ui_get_bitmap(file, NULL, 0, &bitmap));
	VB2_TRY(ui_draw_mapped_bitmap(&bitmap, x, y_center,
				      UI_DROPDOWN_ARROW_SIZE,
				      UI_DROPDOWN_ARROW_SIZE,
				      bg_color,
				      fg_color,
				      flags, reverse));

	/* Draw focus ring */
	if (focused)
		VB2_TRY(draw_focus_ring(x_base, y, width, height, reverse));

	return VB2_SUCCESS;
}

vb2_error_t ui_draw_language_header(const struct ui_menu *menu,
				    const struct ui_state *state,
				    const struct ui_state *prev_state)
{
	if (menu->num_items == 0 ||
	    menu->items[0].type != UI_MENU_ITEM_TYPE_LANGUAGE)
		return VB2_SUCCESS;

	bool focused = is_menu_item_focused(state, 0);
	bool prev_focused = is_menu_item_focused(prev_state, 0);
	bool expanded = is_dropdown_expanded(state, 0);
	bool prev_expanded = is_dropdown_expanded(prev_state, 0);

	if (!prev_state ||
	    prev_state->screen != state->screen ||
	    prev_state->locale != state->locale ||
	    prev_state->error_code != state->error_code ||
	    prev_focused != focused ||
	    prev_expanded != expanded) {
		return ui_draw_h2_dropdown(&menu->items[0], state, UI_MARGIN_H,
					   UI_MARGIN_TOP + UI_LANG_MARGIN_TOP,
					   UI_H2_BUTTON_HEIGHT, focused,
					   expanded);
	}

	return VB2_SUCCESS;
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
	const struct rgb_color *bg_color = &ui_color_bg;
	const struct rgb_color *fg_color = &ui_color_button;
	const struct rgb_color *border_color = focused ?
		&ui_color_button_focus_ring : &ui_color_h3_button_border;
	const char *file;
	const char *locale_code = state->locale->code;
	const int reverse = state->locale->rtl;

	VB2_TRY(ui_get_item_file(item, state, &file));
	if (!file) {
		UI_ERROR("No H3 button image filename\n");
		return VB2_ERROR_UI_DRAW_FAILURE;
	}

	/* Get button width */
	VB2_TRY(ui_get_bitmap(file, locale_code, 0, &bitmap));
	VB2_TRY(ui_get_bitmap_width(&bitmap, UI_BUTTON_TEXT_HEIGHT,
				    &text_width));
	width = UI_BUTTON_PADDING_H * 2 + text_width;
	if (item->icon_file)
		width += UI_H3_BUTTON_ICON_SIZE + UI_H3_BUTTON_ICON_MARGIN_R;

	/* Clear button area */
	VB2_TRY(ui_draw_rounded_box(x_base, y, width, height,
				    bg_color, 0, height / 2,
				    reverse));

	/* Draw button icon */
	x += UI_BUTTON_PADDING_H;
	if (item->icon_file) {
		VB2_TRY(ui_get_bitmap(item->icon_file, NULL, 0, &bitmap));
		VB2_TRY(ui_draw_mapped_bitmap(&bitmap, x, y_center,
					      UI_H3_BUTTON_ICON_SIZE,
					      UI_H3_BUTTON_ICON_SIZE,
					      bg_color, fg_color,
					      flags, reverse));
		x += UI_H3_BUTTON_ICON_SIZE + UI_H3_BUTTON_ICON_MARGIN_R;
	}

	/* Draw button text */
	VB2_TRY(ui_get_bitmap(file, locale_code, 0, &bitmap));
	VB2_TRY(ui_draw_mapped_bitmap(&bitmap, x, y_center,
				      UI_SIZE_AUTO, UI_BUTTON_TEXT_HEIGHT,
				      bg_color, fg_color,
				      flags, reverse));

	/* Draw button border */
	VB2_TRY(ui_draw_rounded_box(x_base, y, width, height,
				    border_color,
				    UI_H3_BUTTON_BORDER_THICKNESS,
				    height / 2, reverse));

	return VB2_SUCCESS;
}

static void update_scroll_begin(uint32_t *begin, size_t total,
				size_t items_per_page, size_t focused_pos)
{
	if (items_per_page == 0 || total <= items_per_page) {
		*begin = 0;
		return;
	}

	if (*begin == UI_SCROLL_BEGIN_UNSET) {
		const size_t target_pos = (items_per_page - 1) / 2;
		*begin = focused_pos > target_pos ? focused_pos - target_pos : 0;
	} else if (focused_pos < *begin) {
		*begin = focused_pos;
	} else if (focused_pos >= *begin + items_per_page) {
		*begin = focused_pos - items_per_page + 1;
	}

	/* Keep the last page full, e.g. after items are hidden. */
	*begin = MIN(*begin, total - items_per_page);
}

static vb2_error_t draw_list_item_box(int32_t x, int32_t y,
				      int32_t width, int32_t height,
				      const struct rgb_color *rgb,
				      int32_t radius_top, int32_t radius_bottom,
				      int reverse)
{
	const int32_t radius = MAX(radius_top, radius_bottom);
	const int32_t half = height / 2;

	/*
	 * Draw the box with the larger radius, and then cover the half with
	 * the smaller radius.
	 */
	VB2_TRY(ui_draw_rounded_box(x, y, width, height, rgb, 0, radius,
				    reverse));
	if (radius_top < radius)
		VB2_TRY(ui_draw_rounded_box(x, y, width, half, rgb, 0,
					    radius_top, reverse));
	else if (radius_bottom < radius)
		VB2_TRY(ui_draw_rounded_box(x, y + half, width, height - half,
					    rgb, 0, radius_bottom, reverse));
	return VB2_SUCCESS;
}

static vb2_error_t draw_list(const struct ui_menu *menu,
			     struct ui_state *state, int *index,
			     int32_t *y, int32_t *out_focused_item_y)
{
	const int first = *index;
	struct ui_menu_state *ms = &state->menu_state;
	const int reverse = state->locale->rtl;
	const int32_t x = UI_MARGIN_H;
	const int32_t w = UI_LIST_WIDTH;
	const int32_t h = UI_LIST_ITEM_HEIGHT;
	const int32_t pitch = h + UI_LIST_ITEM_SPACING;
	const int32_t t = UI_BUTTON_FOCUS_RING_THICKNESS;
	const int32_t max_text_width = w - UI_LIST_ITEM_PADDING_H * 2;
	size_t total = 0, focused_pos = 0;
	bool focused_in_list = false;
	int end, i;

	for (end = first; end < menu->num_items; end++) {
		if (menu->items[end].type != UI_MENU_ITEM_TYPE_LIST)
			break;
		if (UI_GET_BIT(ms->hidden_item_mask, end))
			continue;
		if (end == ms->focused_item) {
			focused_pos = total;
			focused_in_list = true;
		}
		total++;
	}
	*index = end - 1;

	const size_t items_per_page = MIN(total, (size_t)UI_LIST_MAX_ITEMS);
	const int32_t list_h = pitch * items_per_page - UI_LIST_ITEM_SPACING;

	/*
	 * If the focused item is not in the list (e.g. below the list), keep
	 * the list where it was, or show it from the top when it is first
	 * shown.
	 */
	if (!focused_in_list)
		focused_pos = ms->scroll_begin == UI_SCROLL_BEGIN_UNSET ?
			0 : MIN((size_t)ms->scroll_begin, total - 1);
	update_scroll_begin(&ms->scroll_begin, total, items_per_page,
			    focused_pos);
	const size_t id_begin = ms->scroll_begin;

	/* Clear the list area, including the gaps between items. */
	VB2_TRY(ui_draw_box(x, *y,
			    w + UI_SCROLLBAR_MARGIN_LEFT + UI_SCROLLBAR_WIDTH,
			    list_h, &ui_color_bg, reverse));

	size_t pos = 0, slot = 0;
	for (i = first; i < end && slot < items_per_page; i++) {
		if (UI_GET_BIT(ms->hidden_item_mask, i))
			continue;
		if (pos++ < id_begin)
			continue;

		const struct ui_menu_item *item = &menu->items[i];
		const int32_t item_y = *y + pitch * slot;
		const int32_t r_top = slot == 0 ?
			UI_LIST_BORDER_RADIUS : UI_LIST_ITEM_RADIUS;
		const int32_t r_bottom = slot == items_per_page - 1 ?
			UI_LIST_BORDER_RADIUS : UI_LIST_ITEM_RADIUS;
		int32_t text_height = UI_LIST_TEXT_HEIGHT;
		int32_t text_width;

		if (is_menu_item_focused(state, i)) {
			*out_focused_item_y = item_y;
			VB2_TRY(draw_list_item_box(
				x, item_y, w, h, &ui_color_button_focus_ring,
				r_top, r_bottom, reverse));
			VB2_TRY(draw_list_item_box(
				x + t, item_y + t, w - t * 2, h - t * 2,
				&ui_color_sub_menu_bg, r_top - t, r_bottom - t,
				reverse));
		} else {
			VB2_TRY(draw_list_item_box(x, item_y, w, h,
						   &ui_color_sub_menu_bg,
						   r_top, r_bottom, reverse));
		}

		/* Shrink the text if it is too wide. */
		VB2_TRY(ui_get_text_width(item->name, text_height,
					  &text_width));
		if (text_width > max_text_width)
			text_height = text_height * max_text_width /
				text_width;
		VB2_TRY(ui_draw_text(item->name, x + UI_LIST_ITEM_PADDING_H,
				     item_y + h / 2, text_height,
				     &ui_color_sub_menu_bg, &ui_color_fg,
				     PIVOT_H_LEFT | PIVOT_V_CENTER, reverse));
		slot++;
	}

	if (total > items_per_page)
		VB2_TRY(ui_draw_scrollbar(x + w, *y, list_h, id_begin, total,
					  items_per_page,
					  &ui_color_scrollbar_track, reverse));

	*y += list_h;
	return VB2_SUCCESS;
}

static vb2_error_t draw_root_menu_items(const struct ui_menu *menu,
					struct ui_state *state,
					int32_t y,
					int32_t *out_focused_item_y)
{
	int i;
	int32_t x;
	const struct ui_menu_state *ms = &state->menu_state;

	*out_focused_item_y = 0;

	/* H1 and H2 dropdown trigger buttons */
	x = UI_MARGIN_H;
	bool prev_is_h1 = false;
	for (i = 0; i < menu->num_items; i++) {
		if (UI_GET_BIT(ms->hidden_item_mask, i))
			continue;

		const struct ui_menu_item *item = &menu->items[i];
		if (item->type == UI_MENU_ITEM_TYPE_LIST) {
			/* Draw the consecutive list items at once. */
			y += UI_LIST_MARGIN_TOP;
			VB2_TRY(draw_list(menu, state, &i, &y,
					  out_focused_item_y));
			y += UI_LIST_MARGIN_BOTTOM;
			prev_is_h1 = false;
			continue;
		}

		if (item->type != UI_MENU_ITEM_TYPE_H1 &&
		    item->type != UI_MENU_ITEM_TYPE_H2_DROPDOWN)
			continue;

		if (item->type == UI_MENU_ITEM_TYPE_H2_DROPDOWN && prev_is_h1)
			y += UI_DROPDOWN_MARGIN_TOP;

		if (i == ms->focused_item)
			*out_focused_item_y = y;

		bool is_focused = is_menu_item_focused(state, i);

		if (item->type == UI_MENU_ITEM_TYPE_H1) {
			int32_t width;

			VB2_TRY(ui_get_h1_button_width(item, state, &width));
			VB2_TRY(ui_draw_h1_button(item, state, x, y, width,
						  UI_H1_BUTTON_HEIGHT,
						  is_focused));
		} else {
			bool is_expanded = is_dropdown_expanded(state, i);
			VB2_TRY(ui_draw_h2_dropdown(item, state, x, y,
						    UI_H2_BUTTON_HEIGHT,
						    is_focused, is_expanded));
		}

		prev_is_h1 = (item->type == UI_MENU_ITEM_TYPE_H1);
		y += (prev_is_h1 ?
		      UI_H1_BUTTON_HEIGHT : UI_H2_BUTTON_HEIGHT) +
		     UI_BUTTON_MARGIN_V;
	}

	/* H3 buttons (anchored to bottom) */
	x = UI_MARGIN_H;
	VB2_TRY(ui_get_footer_y(state->locale->code, &y));
	y -= UI_FOOTER_MARGIN_TOP + UI_H3_BUTTON_HEIGHT;
	for (i = menu->num_items - 1; i >= 0; i--) {
		if (UI_GET_BIT(ms->hidden_item_mask, i))
			continue;
		if (menu->items[i].type != UI_MENU_ITEM_TYPE_H3)
			continue;
		if (i == ms->focused_item)
			*out_focused_item_y = y;
		VB2_TRY(ui_draw_h3_button(&menu->items[i], state,
					  x, y, UI_H3_BUTTON_HEIGHT,
					  ms->focused_item == i));
		y -= UI_H3_BUTTON_HEIGHT + UI_BUTTON_MARGIN_V;
	}

	return VB2_SUCCESS;
}

static vb2_error_t ui_draw_sub_menu_item_focus(int32_t x, int32_t y,
					       int32_t width, int32_t height,
					       bool is_first, bool is_last,
					       int reverse)
{
	const uint32_t radius = UI_SUB_MENU_BORDER_RADIUS;
	const uint32_t thickness = UI_BUTTON_FOCUS_RING_THICKNESS;
	const struct rgb_color *border_color = &ui_color_button_focus_ring;
	const struct rgb_color *bg_color = &ui_color_sub_menu_bg;
	/* Single/first/last items use radius; middle items have square corners (0). */
	uint32_t r = (is_first || is_last) ? radius : 0;

	VB2_TRY(ui_draw_rounded_box(x, y, width, height, border_color,
				    thickness, r, reverse));

	/* If both ends (single item) or neither (middle item), we are done. */
	if (is_first == is_last)
		return VB2_SUCCESS;

	/* Square off bottom corners (if first item) or top corners (if last item). */
	int32_t corner_y = is_first ? (y + height - radius) : y;
	int32_t h_border_y = is_first ? (y + height - thickness) : y;

	/* Left corner */
	VB2_TRY(ui_draw_box(x, corner_y, radius, radius, bg_color, reverse));
	VB2_TRY(ui_draw_box(x, corner_y, thickness, radius,
			    border_color, reverse));
	VB2_TRY(ui_draw_box(x, h_border_y, radius, thickness,
			    border_color, reverse));

	/* Right corner */
	VB2_TRY(ui_draw_box(x + width - radius, corner_y, radius, radius,
			    bg_color, reverse));
	VB2_TRY(ui_draw_box(x + width - thickness, corner_y, thickness, radius,
			    border_color, reverse));
	VB2_TRY(ui_draw_box(x + width - radius, h_border_y, radius, thickness,
			    border_color, reverse));

	return VB2_SUCCESS;
}

static vb2_error_t ui_get_sub_menu_width(const struct ui_menu *menu,
					 const struct ui_menu_state *menu_state,
					 const struct ui_state *state,
					 bool has_scrollbar,
					 int32_t *out_width)
{
	int32_t max_item_width = 0;

	for (size_t i = 0; i < menu->num_items; i++) {
		if (UI_GET_BIT(menu_state->hidden_item_mask, i))
			continue;

		const struct ui_menu_item *item = &menu->items[i];
		const char *file;
		struct ui_bitmap bitmap;
		const char *locale_code = ui_get_item_locale_code(item, state);
		int32_t text_width;

		VB2_TRY(ui_get_item_file(item, state, &file));
		if (!file) {
			UI_ERROR("Sub-menu item #%zu: no .file\n", i);
			return VB2_ERROR_UI_DRAW_FAILURE;
		}

		VB2_TRY(ui_get_bitmap(file, locale_code, 0, &bitmap));
		VB2_TRY(ui_get_bitmap_width(&bitmap,
					    UI_BUTTON_TEXT_HEIGHT,
					    &text_width));
		max_item_width = MAX(max_item_width, text_width);
	}

	int32_t padding = UI_SUB_MENU_PADDING_H * 2;
	int32_t width = max_item_width + padding;
	width = MAX(width, UI_SUB_MENU_MIN_WIDTH);

	int32_t total_width = width;
	if (has_scrollbar)
		total_width += UI_SCROLLBAR_MARGIN_LEFT + UI_SCROLLBAR_WIDTH;

	const int32_t max_width = UI_SCALE - UI_MARGIN_H * 2;
	if (total_width > max_width) {
		UI_ERROR("Sub-menu width %d exceeds max width %d\n",
			 total_width, max_width);
		return VB2_ERROR_UI_DRAW_FAILURE;
	}

	*out_width = width;
	return VB2_SUCCESS;
}

static vb2_error_t ui_draw_sub_menu(struct ui_context *ui,
				    struct ui_menu_state *menu_state,
				    int32_t focused_item_y)
{
	if (!menu_state || !menu_state->menu || menu_state->menu->num_items == 0) {
		UI_WARN("Sub-menu is empty or uninitialized\n");
		return VB2_SUCCESS;
	}

	const struct ui_menu *sub_menu = menu_state->menu;
	const struct ui_state *state = ui->state;
	const int reverse = state->locale->rtl;
	size_t total_items = 0;
	size_t focused_pos = 0;

	for (size_t i = 0; i < sub_menu->num_items; i++) {
		if (UI_GET_BIT(menu_state->hidden_item_mask, i))
			continue;
		if (i == menu_state->focused_item)
			focused_pos = total_items;
		total_items++;
	}
	if (total_items == 0)
		return VB2_SUCCESS;

	int32_t box_x = UI_MARGIN_H;
	int32_t item_h = UI_SUB_MENU_ITEM_HEIGHT;
	int32_t box_y = focused_item_y + UI_H2_BUTTON_HEIGHT +
		UI_SUB_MENU_PADDING_V;

	int32_t max_available_h = UI_SCALE - box_y;
	if (max_available_h < item_h) {
		UI_ERROR("No vertical space available for sub-menu (%d < %d)\n",
			 max_available_h, item_h);
		return VB2_ERROR_UI_DRAW_FAILURE;
	}

	size_t max_items = MIN((size_t)(max_available_h / item_h),
			       UI_SUB_MENU_MAX_ITEMS);
	size_t items_per_page = MIN(total_items, max_items);
	int32_t box_h = item_h * items_per_page;
	bool has_scrollbar = total_items > items_per_page;

	int32_t box_w;
	VB2_TRY(ui_get_sub_menu_width(sub_menu, menu_state, state,
				      has_scrollbar, &box_w));

	/*
	 * Calculate the visible window [id_begin, id_begin + items_per_page)
	 * of items to display.
	 */
	update_scroll_begin(&menu_state->scroll_begin, total_items,
			    items_per_page, focused_pos);
	const size_t id_begin = menu_state->scroll_begin;

	/* Background container card */
	VB2_TRY(ui_draw_rounded_box(box_x, box_y, box_w, box_h,
				    &ui_color_sub_menu_bg, 0,
				    UI_SUB_MENU_BORDER_RADIUS, reverse));

	size_t pos = 0, slot = 0;
	for (size_t i = 0; i < sub_menu->num_items; i++) {
		if (UI_GET_BIT(menu_state->hidden_item_mask, i))
			continue;

		if (pos++ < id_begin)
			continue;
		if (slot >= items_per_page)
			break;

		int32_t item_y = box_y + item_h * slot;
		const struct ui_menu_item *item = &sub_menu->items[i];
		bool is_focused = !menu_state->trigger_focused &&
				  (i == menu_state->focused_item);

		if (is_focused) {
			VB2_TRY(ui_draw_sub_menu_item_focus(
				box_x, item_y, box_w, item_h,
				slot == 0,
				slot == items_per_page - 1,
				reverse));
		}

		/* Draw item text */
		int32_t text_x = box_x + UI_SUB_MENU_PADDING_H;
		int32_t text_y = item_y + item_h / 2;
		const char *file;
		struct ui_bitmap bitmap;
		const char *locale_code = ui_get_item_locale_code(item, state);

		VB2_TRY(ui_get_item_file(item, state, &file));
		if (!file) {
			UI_ERROR("Sub-menu item #%zu: no .file\n", i);
			return VB2_ERROR_UI_DRAW_FAILURE;
		}
		VB2_TRY(ui_get_bitmap(file, locale_code, 0, &bitmap));
		VB2_TRY(ui_draw_mapped_bitmap(&bitmap, text_x, text_y,
					      UI_SIZE_AUTO,
					      UI_BUTTON_TEXT_HEIGHT,
					      &ui_color_sub_menu_bg,
					      &ui_color_fg,
					      PIVOT_H_LEFT | PIVOT_V_CENTER,
					      reverse));

		slot++;
	}

	/* Draw scrollbar if there are more items than fit on the page */
	if (total_items > items_per_page) {
		VB2_TRY(ui_draw_scrollbar(box_x + box_w, box_y,
					  box_h, id_begin,
					  total_items, items_per_page,
					  &ui_color_scrollbar_track, reverse));
	}

	return VB2_SUCCESS;
}

vb2_error_t ui_draw_menu_items(struct ui_context *ui,
			       const struct ui_menu *menu,
			       const struct ui_state *prev_state, int32_t y)
{
	struct ui_state *state = ui->state;
	const bool has_lang_dropdown =
		menu->num_items > 0 &&
		menu->items[0].type == UI_MENU_ITEM_TYPE_LANGUAGE;
	int32_t focused_item_y = 0;

	VB2_TRY(draw_root_menu_items(menu, state, y, &focused_item_y));

	if (has_lang_dropdown && state->menu_state.focused_item == 0)
		focused_item_y = UI_MARGIN_TOP + UI_LANG_MARGIN_TOP;

	if (state->is_sub_menu_active)
		VB2_TRY(ui_draw_sub_menu(ui, &state->sub_menu_state,
					 focused_item_y));

	return VB2_SUCCESS;
}

vb2_error_t ui_draw_battery(const struct ui_battery *battery)
{
	const struct ui_battery_icon *icon = ui_battery_get_icon(battery);
	const int32_t x_center = UI_SCALE - UI_BATTERY_MARGIN_RIGHT -
				 UI_BATTERY_WIDTH / 2;
	const int32_t y_center = UI_BATTERY_MARGIN_TOP + UI_BATTERY_HEIGHT / 2;
	struct ui_bitmap bitmap;

	/* Clear the icon drawn before, in case the battery disappears. */
	if (!icon)
		return ui_draw_box(x_center - UI_BATTERY_ICON_SIZE / 2,
				   y_center - UI_BATTERY_ICON_SIZE / 2,
				   UI_BATTERY_ICON_SIZE, UI_BATTERY_ICON_SIZE,
				   &ui_color_bg, 0);

	VB2_TRY(ui_get_bitmap(icon->file, NULL, 0, &bitmap));
	VB2_TRY(ui_draw_mapped_bitmap(&bitmap, x_center, y_center,
				      UI_SIZE_AUTO, UI_BATTERY_ICON_SIZE,
				      &ui_color_bg, icon->color,
				      PIVOT_H_CENTER | PIVOT_V_CENTER, 0));

	return VB2_SUCCESS;
}
