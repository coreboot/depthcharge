/* SPDX-License-Identifier: GPL-2.0 */

#ifndef __VBOOT_UI_STYLE_ANDROID_H__
#define __VBOOT_UI_STYLE_ANDROID_H__

#include <libpayload.h>

/*
 * This is the base used to specify the size and the coordinate of the image.
 * For example, height = 54 means 5.0% of the canvas height.
 */
#define UI_SCALE				1080

/* Margins for all screens. Nothing should be drawn within the margin. */
#define UI_MARGIN_TOP				46
#define UI_MARGIN_H				72

/* For language dropdown header */
#define UI_LANG_MARGIN_TOP			10
#define UI_LANG_MARGIN_BOTTOM			10
#define UI_LANG_BOX_HEIGHT			UI_H2_BUTTON_HEIGHT
#define UI_LANG_BUTTON_MIN_WIDTH		284

/* For scrollbar */
#define UI_SCROLLBAR_WIDTH			4
#define UI_SCROLLBAR_MIN_HEIGHT			20
/* Form a pill/capsule shape with semicircular rounded ends */
#define UI_SCROLLBAR_CORNER_RADIUS		(UI_SCROLLBAR_WIDTH / 2)
/* Margin between the container card and the scrollbar */
#define UI_SCROLLBAR_MARGIN_LEFT		4

/* For screen icon */
#define UI_ICON_BOX_SIZE			56
#define UI_ICON_HEIGHT				50
#define UI_ICON_MARGIN_V			6

/*
 * For battery icon. The battery glyph is centered in the icon, and its height
 * is half of the icon size.
 */
#define UI_BATTERY_WIDTH			32
#define UI_BATTERY_HEIGHT			18
#define UI_BATTERY_MARGIN_TOP			14
#define UI_BATTERY_MARGIN_RIGHT			16
#define UI_BATTERY_ICON_SIZE			(UI_BATTERY_HEIGHT * 2)

/*
 * For each type of text:
 * - *_TEXT_HEIGHT is the height of each line of the text bitmap, which
 *   determines the size of the drawn text. It is the font size in the design
 *   times 1.252, the line height (ascent + descent) of Google Sans Flex,
 *   Google Sans and Google Sans Code relative to the font size.
 * - *_TEXT_LINE_HEIGHT is the line height in the design, which determines the
 *   space taken up by the text in the layout.
 * The text bitmap is vertically centered in that space. If *_TEXT_HEIGHT is
 * larger than *_TEXT_LINE_HEIGHT, the excess height is taken from the margins
 * above and below the text.
 */

/* For title and descriptions */
#define UI_TITLE_TEXT_HEIGHT			63
#define UI_TITLE_TEXT_LINE_HEIGHT		54
#define UI_TITLE_MARGIN_TOP			20
#define UI_TITLE_MARGIN_BOTTOM			20
#define UI_DESC_TEXT_HEIGHT			25
#define UI_DESC_TEXT_LINE_HEIGHT		28
#define UI_DESC_TEXT_LINE_SPACING		10
#define UI_DESC_MARGIN_BOTTOM			48

/* For buttons */
#define UI_BUTTON_TEXT_HEIGHT			23
#define UI_BUTTON_PADDING_H			16
#define UI_BUTTON_FOCUS_RING_THICKNESS		2
#define UI_BUTTON_MARGIN_V			16

/* For H1 buttons */
#define UI_H1_BUTTON_HEIGHT			44

/* For H2 buttons */
#define UI_H2_BUTTON_HEIGHT			48

/* For dropdown trigger */
#define UI_DROPDOWN_ICON_SIZE			24
#define UI_DROPDOWN_ARROW_SIZE			24
#define UI_DROPDOWN_ARROW_MARGIN_H		8
#define UI_DROPDOWN_MARGIN_TOP			24

/* For sub-menu */
#define UI_SUB_MENU_MIN_WIDTH			354
#define UI_SUB_MENU_MAX_ITEMS			6
#define UI_SUB_MENU_ITEM_HEIGHT			64
#define UI_SUB_MENU_PADDING_H			16
#define UI_SUB_MENU_PADDING_V			10
#define UI_SUB_MENU_BORDER_RADIUS		24

/* For list */
#define UI_LIST_WIDTH				700
#define UI_LIST_MARGIN_TOP			20
#define UI_LIST_MARGIN_BOTTOM			51
#define UI_LIST_MAX_ITEMS			4
#define UI_LIST_ITEM_HEIGHT			70
#define UI_LIST_ITEM_SPACING			2
#define UI_LIST_ITEM_PADDING_H			24
/* Radius of the outer corners of the list, and the other corners of items */
#define UI_LIST_BORDER_RADIUS			24
#define UI_LIST_ITEM_RADIUS			4
#define UI_LIST_TEXT_HEIGHT			25

/* For H3 buttons */
#define UI_H3_BUTTON_HEIGHT			44
#define UI_H3_BUTTON_ICON_SIZE			24
#define UI_H3_BUTTON_ICON_MARGIN_R		8
#define UI_H3_BUTTON_BORDER_THICKNESS		2

/* For keycaps */
#define UI_KEYCAP_SIZE				40
#define UI_KEYCAP_ICON_SIZE			22
#define UI_KEYCAP_TEXT_HEIGHT			23
#define UI_KEYCAP_TEXT_LINE_HEIGHT		24
#define UI_KEYCAP_PADDING_H			16
#define UI_KEYCAP_PADDING_V			10
#define UI_KEYCAP_SPACING			6
#define UI_KEYCAP_MARGIN_R			10
#define UI_KEYCAP_BORDER_THICKNESS		2
#define UI_KEYCAP_BORDER_RADIUS			12
#define UI_KEYCAP_TEXT_BOX_HEIGHT		(UI_KEYCAP_TEXT_LINE_HEIGHT + \
						 UI_KEYCAP_PADDING_V * 2)

/* For footer */
#define UI_FOOTER_MARGIN_TOP			26
#define UI_FOOTER_DIVIDER_THICKNESS		2
#define UI_FOOTER_PADDING_TOP			20
#define UI_FOOTER_PADDING_BOTTOM		45
/*
 * The footer is divided into two columns of equal width (UI_SCALE / 2).
 * Each column has an outer padding of UI_MARGIN_H and an inner padding of
 * UI_FOOTER_COL_PADDING_INNER.
 */
#define UI_FOOTER_COL_PADDING_INNER		24
#define UI_FOOTER_TEXT_HEIGHT			23
#define UI_FOOTER_TEXT_LINE_HEIGHT		24
/* Margins between the column headers and the content of the columns */
#define UI_FOOTER_LEFT_HEADER_MARGIN_BOTTOM	20
#define UI_FOOTER_RIGHT_HEADER_MARGIN_BOTTOM	12
#define UI_FOOTER_ROW_PADDING_V			4
#define UI_FOOTER_ROW_SPACING			6
#define UI_FOOTER_PARA_SPACING			10
#define UI_FOOTER_QR_BOX_SIZE			114
#define UI_FOOTER_QR_BOX_PADDING		8
#define UI_FOOTER_QR_BOX_RADIUS			12
#define UI_FOOTER_QR_BOX_MARGIN_R		20

/* For error box */
#define UI_ERROR_BOX_RADIUS			28
#define UI_ERROR_BOX_WIDTH			440
#define UI_ERROR_BOX_PADDING			24
#define UI_ERROR_BOX_ICON_HEIGHT		40
#define UI_ERROR_BOX_ICON_MARGIN_BOTTOM		16
#define UI_ERROR_BOX_TEXT_HEIGHT		23
#define UI_ERROR_BOX_TEXT_LINE_HEIGHT		24
#define UI_ERROR_BOX_TEXT_MARGIN_BOTTOM		24

/* For full view layout */
#define UI_NAVIGATION_BAR_HEIGHT		68
#define UI_NAVIGATION_BAR_ITEM_SPACING		34
#define UI_NAVIGATION_BAR_TEXT_LINE_HEIGHT	24

/*
 * UI_BOX_* constants define a large textbox taking up the width of the screen.
 * They are used for
 * (1) a fallback message in the case of a broken screen, and
 * (2) a main UI element for viewing a large body of text.
 */
#define UI_BOX_TEXT_HEIGHT			23
#define UI_BOX_TEXT_LINE_HEIGHT			24
#define UI_BOX_PADDING_H			16
#define UI_BOX_PADDING_V			16
#define UI_BOX_BORDER_THICKNESS			0
#define UI_BOX_RADIUS				12
/* Margin below the textbox in full view */
#define UI_BOX_MARGIN_BOTTOM			12

/* For fallback message */
#define UI_FALLBACK_BOX_MARGIN_TOP		275

static const struct rgb_color ui_color_bg		= { 0x1e, 0x1f, 0x20 };
static const struct rgb_color ui_color_fg		= { 0xe3, 0xe3, 0xe3 };
static const struct rgb_color ui_color_footer_fg	= { 0xe3, 0xe3, 0xe3 };
static const struct rgb_color ui_color_keycap_fg	= { 0xc4, 0xc7, 0xc5 };
static const struct rgb_color ui_color_qr_bg		= { 0xff, 0xff, 0xff };
static const struct rgb_color ui_color_qr_fg		= { 0x00, 0x00, 0x00 };
static const struct rgb_color ui_color_icon		= { 0xa8, 0xc7, 0xfa };
static const struct rgb_color ui_color_battery_alert	= { 0xf2, 0xb8, 0xb5 };
static const struct rgb_color ui_color_sub_menu_bg	= { 0x37, 0x39, 0x3b };
static const struct rgb_color ui_color_button		= { 0xa8, 0xc7, 0xfa };
static const struct rgb_color ui_color_button_fg	= { 0x06, 0x2e, 0x6f };
static const struct rgb_color ui_color_button_focus_ring
	= { 0xa8, 0xc7, 0xfa };
static const struct rgb_color ui_color_h2_button_bg	= { 0x00, 0x4a, 0x77 };
static const struct rgb_color ui_color_h2_button_fg	= { 0xc2, 0xe7, 0xff };
static const struct rgb_color ui_color_h3_button_border	= { 0x63, 0x5e, 0x53 };
static const struct rgb_color ui_color_border		= { 0x44, 0x47, 0x46 };
static const struct rgb_color ui_color_error_box	= { 0x28, 0x2a, 0x2c };
static const struct rgb_color ui_color_scrollbar	= { 0xa8, 0xc7, 0xfa };
static const struct rgb_color ui_color_scrollbar_track	= { 0x37, 0x39, 0x3b };
static const struct rgb_color ui_color_textbox_bg	= { 0x13, 0x13, 0x14 };

#endif /* __VBOOT_UI_STYLE_ANDROID_H__ */
