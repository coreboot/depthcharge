/* SPDX-License-Identifier: GPL-2.0 */

#ifndef __VBOOT_UI_LAYOUT_H__
#define __VBOOT_UI_LAYOUT_H__

#include <vb2_api.h>

#include "vboot/ui.h"

/*
 * Get the height of a text block.
 *
 * The text bitmap is vertically centered in the text block. The first line of
 * the text takes up line_height, and each additional line takes up
 * text_height, because the lines in the bitmap are text_height apart.
 *
 * @param bitmap	Text bitmap.
 * @param text_height	Height of each line of the bitmap.
 * @param line_height	Line height of the text in the design.
 *
 * @return The height of the text block.
 */
int32_t ui_get_text_block_height(const struct ui_bitmap *bitmap,
				 int32_t text_height,
				 int32_t line_height);

/*
 * Get the number of leading characters of |text| that fit in |max_width|
 * when drawn with |height|.
 */
vb2_error_t ui_get_fitting_text_len(const char *text, int32_t height,
				    int32_t max_width, size_t *len);

/*
 * Get the device name from VPD, falling back to HWID or "NOT FOUND".
 *
 * @return Cached device name string.
 */
const char *ui_get_device_name(void);

/*
 * Get the bitmap filename for a menu item via get_file() or .file.
 *
 * @param item		Menu item.
 * @param state		Current UI state.
 * @param out_file	Pointer to receive the filename (may be NULL).
 *
 * @return VB2_SUCCESS on success, or VB2_ERROR_UI_DRAW_FAILURE if get_file()
 * returns NULL.
 */
vb2_error_t ui_get_item_file(const struct ui_menu_item *item,
			     const struct ui_state *state,
			     const char **out_file);

/*
 * Get the locale code for looking up a menu item's bitmap.
 *
 * @param item		Menu item.
 * @param state		Current UI state.
 *
 * @return NULL for generic-archive items, or state->locale->code.
 */
const char *ui_get_item_locale_code(const struct ui_menu_item *item,
				    const struct ui_state *state);

/*
 * Style-specific layout hooks implemented by layout_android.c /
 * layout_chromeos.c and called by shared layout.c.
 */

/* Get the y-coordinate of the top of the footer. */
vb2_error_t ui_get_footer_y(const char *locale_code, int32_t *y);

/* Draw the screen footer. */
vb2_error_t ui_draw_footer(const struct ui_state *state);

/* Draw the navigation bar at y for full-view screens. */
vb2_error_t ui_draw_navigation_bar(const struct ui_state *state, int32_t y);

/* Draw the screen icon (if any) and advance *y past it. */
vb2_error_t ui_draw_screen_icon(const struct ui_state *state, int32_t *y);

/* Draw the icon inside the error dialog box. */
vb2_error_t ui_draw_error_box_icon(int32_t box_x, int32_t y, int reverse);

/* Draw the language header if the menu starts with a language item. */
vb2_error_t ui_draw_language_header(const struct ui_menu *menu,
				    const struct ui_state *state,
				    const struct ui_state *prev_state);

/* Get the width of a single H1 button based on its text width. */
vb2_error_t ui_get_h1_button_width(const struct ui_menu_item *item,
				   const struct ui_state *state,
				   int32_t *button_width);

/* Draw an H1 button with the given width and height. */
vb2_error_t ui_draw_h1_button(const struct ui_menu_item *item,
			      const struct ui_state *state,
			      int32_t x, int32_t y,
			      int32_t width, int32_t height,
			      int focused);

/* Draw menu items (and any active sub-menu overlay). */
vb2_error_t ui_draw_menu_items(struct ui_context *ui,
			       const struct ui_menu *menu,
			       const struct ui_state *prev_state, int32_t y);

#endif /* __VBOOT_UI_LAYOUT_H__ */
