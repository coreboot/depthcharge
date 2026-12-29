/* SPDX-License-Identifier: GPL-2.0 */

#ifndef __VBOOT_UI_STYLE_CHROMEOS_H__
#define __VBOOT_UI_STYLE_CHROMEOS_H__

#include <libpayload.h>

/*
 * This is the base used to specify the size and the coordinate of the image.
 * For example, height = 40 means 4.0% of the canvas height.
 */
#define UI_SCALE				1000

/* Margins for all screens. Nothing should be drawn within the margin. */
#define UI_MARGIN_TOP				30
#define UI_MARGIN_BOTTOM			50
#define UI_MARGIN_H				50

/* For language dropdown header */
#define UI_LANG_MARGIN_TOP			0
#define UI_LANG_BOX_HEIGHT			40
#define UI_LANG_ICON_MARGIN_H			15
#define UI_LANG_ICON_GLOBE_SIZE			20
#define UI_LANG_TEXT_WIDTH			240
#define UI_LANG_TEXT_HEIGHT			24
#define UI_LANG_ICON_ARROW_SIZE			24
#define UI_LANG_BORDER_THICKNESS		3
#define UI_LANG_BORDER_RADIUS			8
#define UI_LANG_MARGIN_BOTTOM			110

/* For language dropdown menu content */
#define UI_LANG_MENU_MARGIN_TOP			15
#define UI_LANG_MENU_BOX_HEIGHT			48
#define UI_LANG_MENU_TEXT_HEIGHT		26
#define UI_LANG_MENU_BORDER_THICKNESS		2

/* For scrollbar */
#define UI_SCROLLBAR_WIDTH			4
#define UI_SCROLLBAR_MIN_HEIGHT			20
#define UI_SCROLLBAR_CORNER_RADIUS		(UI_SCROLLBAR_WIDTH / 2)
#define UI_SCROLLBAR_MARGIN_LEFT		4

/* For screen icon */
#define UI_ICON_HEIGHT				45
#define UI_ICON_MARGIN_BOTTOM			58

/* For step icons */
#define UI_STEP_ICON_HEIGHT			28
#define UI_STEP_ICON_MARGIN_H			7
#define UI_STEP_ICON_SEPARATOR_WIDTH		60

/* For title and descriptions */
#define UI_TITLE_TEXT_HEIGHT			42
#define UI_TITLE_TEXT_LINE_HEIGHT		42
#define UI_TITLE_MARGIN_TOP			0
#define UI_TITLE_MARGIN_BOTTOM			30
#define UI_DESC_TEXT_HEIGHT			24
#define UI_DESC_TEXT_LINE_HEIGHT		24
#define UI_DESC_TEXT_LINE_SPACING		12
#define UI_DESC_MARGIN_BOTTOM			44

/* For H1 buttons */
#define UI_H1_BUTTON_HEIGHT			40
#define UI_BUTTON_TEXT_HEIGHT			20
#define UI_BUTTON_TEXT_PADDING_H		40
#define UI_BUTTON_BORDER_THICKNESS		2
#define UI_BUTTON_FOCUS_RING_THICKNESS		3
#define UI_BUTTON_BORDER_RADIUS			8
#define UI_BUTTON_MARGIN_V			10

/* For H3 buttons */
#define UI_H3_BUTTON_HEIGHT			40
#define UI_H3_BUTTON_PADDING_LEFT		16
#define UI_H3_BUTTON_ICON_SIZE			24
#define UI_H3_BUTTON_ICON_MARGIN_R		20
#define UI_H3_BUTTON_ARROW_SIZE			20
#define UI_H3_BUTTON_ARROW_MARGIN_H		15
#define UI_H3_BUTTON_BORDER_THICKNESS		3

/* For footer */
#define UI_FOOTER_MARGIN_TOP			30
#define UI_FOOTER_HEIGHT			128
#define UI_FOOTER_TEXT_HEIGHT			20
#define UI_FOOTER_COL1_MARGIN_RIGHT		20
#define UI_FOOTER_COL2_LINE_SPACING		4
#define UI_FOOTER_COL2_MARGIN_RIGHT		40
#define UI_FOOTER_COL3_MARGIN_LEFT		40
#define UI_FOOTER_COL3_SPACING_MIN		5
#define UI_FOOTER_COL3_PARA_SPACING		48
#define UI_FOOTER_COL3_ICON_HEIGHT		30
#define UI_FOOTER_COL3_ICON_SPACING		5

/* For error box */
#define UI_ERROR_BOX_RADIUS			12
#define UI_ERROR_BOX_WIDTH			500
#define UI_ERROR_BOX_PADDING			30
#define UI_ERROR_BOX_ICON_HEIGHT		40
#define UI_ERROR_BOX_ICON_MARGIN_BOTTOM		20
#define UI_ERROR_BOX_TEXT_HEIGHT		24
#define UI_ERROR_BOX_TEXT_LINE_HEIGHT		24
#define UI_ERROR_BOX_TEXT_MARGIN_BOTTOM		20

/* For full view layout */
#define UI_NAVIGATION_BAR_ICON_SPACING		5
#define UI_NAVIGATION_BAR_HEIGHT		30
#define UI_NAVIGATION_BAR_MARGIN		8

/*
 * UI_BOX_* constants define a large textbox taking up the width of the screen.
 * They are used for
 * (1) a fallback message in the case of a broken screen, and
 * (2) a main UI element for viewing a large body of text.
 */
#define UI_BOX_TEXT_HEIGHT			20
#define UI_BOX_TEXT_LINE_SPACING		2
#define UI_BOX_TEXT_LINE_HEIGHT			(UI_BOX_TEXT_HEIGHT + \
						 UI_BOX_TEXT_LINE_SPACING)
#define UI_BOX_PADDING_H			17
#define UI_BOX_PADDING_V			11
#define UI_BOX_BORDER_THICKNESS			2
#define UI_BOX_RADIUS				6
/* Margin below the textbox in full view (bottom navigation bar + margins) */
#define UI_BOX_MARGIN_BOTTOM			(UI_NAVIGATION_BAR_MARGIN * 2 + \
						 UI_NAVIGATION_BAR_HEIGHT)

/* For fallback message */
#define UI_FALLBACK_BOX_MARGIN_TOP		275

static const struct rgb_color ui_color_bg		= { 0x20, 0x21, 0x24 };
static const struct rgb_color ui_color_fg		= { 0xe8, 0xea, 0xed };
static const struct rgb_color ui_color_footer_fg	= { 0x9a, 0xa0, 0xa6 };
static const struct rgb_color ui_color_lang_header_bg	= { 0x16, 0x17, 0x19 };
static const struct rgb_color ui_color_lang_header_border
	= { 0x52, 0x68, 0x8a };
static const struct rgb_color ui_color_lang_menu_bg	= { 0x2d, 0x2e, 0x30 };
static const struct rgb_color ui_color_lang_menu_border	= { 0x49, 0x57, 0x70 };
static const struct rgb_color ui_color_button		= { 0x8a, 0xb4, 0xf8 };
static const struct rgb_color ui_color_button_border	= { 0x4c, 0x4d, 0x4f };
static const struct rgb_color ui_color_button_focus_ring
	= { 0x4a, 0x5b, 0x78 };
static const struct rgb_color ui_color_h3_button_bg	= { 0x2a, 0x2f, 0x39 };
static const struct rgb_color ui_color_h3_button_border	= { 0x4a, 0x5b, 0x78 };
static const struct rgb_color ui_color_border		= { 0x3f, 0x40, 0x42 };
static const struct rgb_color ui_color_error_box	= { 0x20, 0x21, 0x24 };
static const struct rgb_color ui_color_scrollbar	= { 0x6c, 0x6d, 0x6e };
static const struct rgb_color ui_color_scrollbar_track	= { 0x2d, 0x2e, 0x30 };
static const struct rgb_color ui_color_textbox_bg	= { 0x20, 0x21, 0x24 };

#endif /* __VBOOT_UI_STYLE_CHROMEOS_H__ */
