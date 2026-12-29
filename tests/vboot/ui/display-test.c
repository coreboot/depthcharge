// SPDX-License-Identifier: GPL-2.0

#include <tests/test.h>
#include <vb2_api.h>
#include <vboot/ui.h>

#include "drivers/ec/cros/ec.h"
#include "drivers/video/display.h"

int display_init(void)
{
	return 0;
}

int backlight_update(bool enable)
{
	return 0;
}

int cros_ec_set_ap_fw_state(const uint32_t *words, size_t len)
{
	check_expected(len);
	check_expected_ptr(words);
	return 0;
}

vb2_error_t ui_draw_error_box(const char *file, const char *url_file,
			      const struct ui_state *state)
{
	return mock_type(vb2_error_t);
}

#define EXPECT_AP_FW_STATE(...) do { \
	static const uint32_t _expected[] = { __VA_ARGS__ }; \
	expect_value(cros_ec_set_ap_fw_state, len, ARRAY_SIZE(_expected)); \
	expect_memory(cros_ec_set_ap_fw_state, words, _expected, \
		      sizeof(_expected)); \
} while (0)

static const struct ui_locale test_locale = {
	.id = 0,
	.code = "en",
};

static const struct ui_screen_info test_fw_sync_screen = {
	.id = UI_SCREEN_FIRMWARE_SYNC,
	.name = "Firmware sync",
};

static const struct ui_menu_item test_sub_items[] = {
	{
		.id = UI_MENU_ITEM_ADV_UNLOCK_BOOTLOADER,
		.name = "Unlock bootloader",
	},
	{
		.id = UI_MENU_ITEM_ADV_DEBUG_INFO,
		.name = "Debug info",
	},
};

static const struct ui_menu test_sub_menu = {
	.num_items = ARRAY_SIZE(test_sub_items),
	.items = test_sub_items,
};

static const struct ui_menu_item test_menu_items[] = {
	{
		.id = UI_MENU_ITEM_LANGUAGE_SELECT,
		.name = "Language selection",
		.type = UI_MENU_ITEM_TYPE_LANGUAGE,
	},
	{
		.id = UI_MENU_ITEM_REC_DISK,
		.name = "Use USB drive or SD card",
	},
	{
		.id = UI_MENU_ITEM_REC_INTERNET,
		.name = "Use internet connection",
	},
	{
		.id = UI_MENU_ITEM_ADVANCED_OPTIONS,
		.name = "Advanced options",
		.type = UI_MENU_ITEM_TYPE_H2_DROPDOWN,
		.sub_menu = &test_sub_menu,
	},
};

static const struct ui_screen_info test_recovery_screen = {
	.id = UI_SCREEN_RECOVERY_SELECT,
	.name = "Recovery method selection",
	.menu = {
		.num_items = ARRAY_SIZE(test_menu_items),
		.items = test_menu_items,
	},
};

static const struct ui_screen_info test_broken_screen = {
	.id = UI_SCREEN_RECOVERY_BROKEN,
	.name = "Recover broken device",
	.menu = {
		.num_items = ARRAY_SIZE(test_menu_items),
		.items = test_menu_items,
	},
};

static void init_ui_state(struct ui_context *ui, struct ui_state *state,
			  const struct ui_screen_info *screen,
			  uint32_t focused_item)
{
	memset(ui, 0, sizeof(*ui));
	memset(state, 0, sizeof(*state));
	state->locale = &test_locale;
	state->screen = screen;
	state->menu_state.menu = &screen->menu;
	state->menu_state.focused_item = focused_item;
	ui->state = state;
}

static void test_display_menuless_screen(void **state)
{
	struct ui_context ui;
	struct ui_state cur, prev;

	init_ui_state(&ui, &cur, &test_fw_sync_screen, 0);

	/* Initial visit reports UI_MENU_ITEM_NONE. */
	EXPECT_AP_FW_STATE(UI_SCREEN_FIRMWARE_SYNC, UI_MENU_ITEM_NONE,
			   UI_MENU_ITEM_NONE, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, NULL), VB2_SUCCESS);

	/* Redrawing the same menuless screen still reports state. */
	prev = cur;
	cur.current_page = 1;
	EXPECT_AP_FW_STATE(UI_SCREEN_FIRMWARE_SYNC, UI_MENU_ITEM_NONE,
			   UI_MENU_ITEM_NONE, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);
}

static void test_display_menu_focus_and_screen_change(void **state)
{
	struct ui_context ui;
	struct ui_state cur, prev;

	init_ui_state(&ui, &cur, &test_recovery_screen, 1);

	/* Initial visit reports initial focused item ID. */
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT, UI_MENU_ITEM_REC_DISK,
			   UI_MENU_ITEM_NONE, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, NULL), VB2_SUCCESS);

	/* Redrawing without screen or focus change still reports state. */
	prev = cur;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT, UI_MENU_ITEM_REC_DISK,
			   UI_MENU_ITEM_NONE, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);

	/* Moving focus to another item reports the new menu item ID. */
	prev = cur;
	cur.menu_state.focused_item = 2;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT,
			   UI_MENU_ITEM_REC_INTERNET,
			   UI_MENU_ITEM_NONE, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);

	/* Focus on shared item, then change screen with same item ID. */
	prev = cur;
	cur.menu_state.focused_item = 0;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT,
			   UI_MENU_ITEM_LANGUAGE_SELECT,
			   UI_MENU_ITEM_NONE, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);

	prev = cur;
	cur.screen = &test_broken_screen;
	cur.menu_state.menu = &test_broken_screen.menu;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_BROKEN,
			   UI_MENU_ITEM_LANGUAGE_SELECT,
			   UI_MENU_ITEM_NONE, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);

	/* Out-of-bounds focused_item falls back to UI_MENU_ITEM_NONE. */
	prev = cur;
	cur.menu_state.focused_item = ARRAY_SIZE(test_menu_items);
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_BROKEN, UI_MENU_ITEM_NONE,
			   UI_MENU_ITEM_NONE, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);
}

static void test_display_sub_menu_focus(void **state)
{
	struct ui_context ui;
	struct ui_state cur, prev;

	init_ui_state(&ui, &cur, &test_recovery_screen, 3);
	cur.sub_menu_state.menu = &test_sub_menu;

	/* Focus on Advanced options dropdown trigger (closed). */
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT,
			   UI_MENU_ITEM_ADVANCED_OPTIONS,
			   UI_MENU_ITEM_NONE, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, NULL), VB2_SUCCESS);

	/* Open sub-menu: reports sub-menu item 0 and trigger ID. */
	prev = cur;
	cur.is_sub_menu_active = true;
	cur.sub_menu_state.focused_item = 0;
	cur.sub_menu_state.trigger_focused = false;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT,
			   UI_MENU_ITEM_ADV_UNLOCK_BOOTLOADER,
			   UI_MENU_ITEM_ADVANCED_OPTIONS, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);

	/* Move focus inside sub-menu: reports sub-menu item 1. */
	prev = cur;
	cur.sub_menu_state.focused_item = 1;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT,
			   UI_MENU_ITEM_ADV_DEBUG_INFO,
			   UI_MENU_ITEM_ADVANCED_OPTIONS, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);

	/* Focus back on dropdown trigger while sub-menu is still open. */
	prev = cur;
	cur.sub_menu_state.trigger_focused = true;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT,
			   UI_MENU_ITEM_ADVANCED_OPTIONS,
			   UI_MENU_ITEM_ADVANCED_OPTIONS, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);

	/* Closing sub-menu clears sub_menu word back to UI_MENU_ITEM_NONE. */
	prev = cur;
	cur.is_sub_menu_active = false;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT,
			   UI_MENU_ITEM_ADVANCED_OPTIONS,
			   UI_MENU_ITEM_NONE, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);

	/* Re-open sub-menu and close directly via ESC: reports parent item. */
	prev = cur;
	cur.is_sub_menu_active = true;
	cur.sub_menu_state.focused_item = 0;
	cur.sub_menu_state.trigger_focused = false;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT,
			   UI_MENU_ITEM_ADV_UNLOCK_BOOTLOADER,
			   UI_MENU_ITEM_ADVANCED_OPTIONS, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);

	prev = cur;
	cur.is_sub_menu_active = false;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT,
			   UI_MENU_ITEM_ADVANCED_OPTIONS,
			   UI_MENU_ITEM_NONE, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);
}

static void test_display_error_box(void **state)
{
	struct ui_context ui;
	struct ui_state cur, prev;

	init_ui_state(&ui, &cur, &test_recovery_screen, 1);
	will_return_maybe(ui_draw_error_box, VB2_SUCCESS);

	/* Displaying an error box reports the error code in words[3]. */
	cur.error_code = UI_ERROR_EXTERNAL_BOOT_DISABLED;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT, UI_MENU_ITEM_REC_DISK,
			   UI_MENU_ITEM_NONE, UI_ERROR_EXTERNAL_BOOT_DISABLED);
	assert_int_equal(ui_display(&ui, NULL), VB2_SUCCESS);

	/* Dismissing the error box reports UI_ERROR_NONE. */
	prev = cur;
	cur.error_code = UI_ERROR_NONE;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT, UI_MENU_ITEM_REC_DISK,
			   UI_MENU_ITEM_NONE, UI_ERROR_NONE);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);

	/* Error box shown while a sub-menu is active reports both. */
	prev = cur;
	cur.menu_state.focused_item = 3;
	cur.sub_menu_state.menu = &test_sub_menu;
	cur.is_sub_menu_active = true;
	cur.sub_menu_state.focused_item = 1;
	cur.error_code = UI_ERROR_DEBUG_LOG;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT,
			   UI_MENU_ITEM_ADV_DEBUG_INFO,
			   UI_MENU_ITEM_ADVANCED_OPTIONS, UI_ERROR_DEBUG_LOG);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);
}

static vb2_error_t mock_screen_draw(struct ui_context *ui,
				    const struct ui_state *prev_state)
{
	function_called();
	return VB2_SUCCESS;
}

static void test_display_invalid_error_code(void **state)
{
	struct ui_screen_info screen = test_recovery_screen;
	struct ui_context ui;
	struct ui_state cur;

	screen.draw = mock_screen_draw;
	init_ui_state(&ui, &cur, &screen, 1);
	cur.error_code = UI_ERROR_COUNT;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT, UI_MENU_ITEM_REC_DISK,
			   UI_MENU_ITEM_NONE, UI_ERROR_COUNT);
	expect_function_call(mock_screen_draw);
	assert_int_equal(ui_display(&ui, NULL), VB2_ERROR_INVALID_PARAMETER);
}

static void test_display_error_box_failure(void **state)
{
	struct ui_context ui;
	struct ui_state cur;

	init_ui_state(&ui, &cur, &test_recovery_screen, 1);
	cur.error_code = UI_ERROR_DEBUG_LOG;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT, UI_MENU_ITEM_REC_DISK,
			   UI_MENU_ITEM_NONE, UI_ERROR_DEBUG_LOG);
	will_return(ui_draw_error_box, VB2_ERROR_UI_MISSING_IMAGE);
	assert_int_equal(ui_display(&ui, NULL), VB2_ERROR_UI_MISSING_IMAGE);
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(test_display_menuless_screen),
		cmocka_unit_test(test_display_menu_focus_and_screen_change),
		cmocka_unit_test(test_display_sub_menu_focus),
		cmocka_unit_test(test_display_error_box),
		cmocka_unit_test(test_display_invalid_error_code),
		cmocka_unit_test(test_display_error_box_failure),
	};

	return cmocka_run_group_tests(tests, NULL, NULL);
}
