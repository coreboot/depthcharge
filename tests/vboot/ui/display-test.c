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

static const struct ui_screen_info test_recovery_screen = {
	.id = UI_SCREEN_RECOVERY_SELECT,
	.name = "Recovery method selection",
};

static void init_ui_state(struct ui_context *ui, struct ui_state *state,
			  const struct ui_screen_info *screen)
{
	memset(ui, 0, sizeof(*ui));
	memset(state, 0, sizeof(*state));
	state->locale = &test_locale;
	state->screen = screen;
	state->menu_state.menu = &screen->menu;
	ui->state = state;
}

static void test_display_ap_fw_state(void **state)
{
	struct ui_context ui;
	struct ui_state cur, prev;

	init_ui_state(&ui, &cur, &test_fw_sync_screen);

	/* Initial visit reports the screen ID. */
	EXPECT_AP_FW_STATE(UI_SCREEN_FIRMWARE_SYNC);
	assert_int_equal(ui_display(&ui, NULL), VB2_SUCCESS);

	/* Redrawing the same screen still reports the screen ID. */
	prev = cur;
	cur.current_page = 1;
	EXPECT_AP_FW_STATE(UI_SCREEN_FIRMWARE_SYNC);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);

	/* Changing screen reports the new screen ID. */
	prev = cur;
	cur.screen = &test_recovery_screen;
	cur.menu_state.menu = &test_recovery_screen.menu;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);
}

static void test_display_error_box(void **state)
{
	struct ui_context ui;
	struct ui_state cur, prev;

	init_ui_state(&ui, &cur, &test_recovery_screen);
	will_return_maybe(ui_get_bitmap, VB2_SUCCESS);

	/* Displaying an error box reports the screen ID. */
	cur.error_code = UI_ERROR_EXTERNAL_BOOT_DISABLED;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT);
	assert_int_equal(ui_display(&ui, NULL), VB2_SUCCESS);

	/* Dismissing the error box still reports the screen ID. */
	prev = cur;
	cur.error_code = UI_ERROR_NONE;
	EXPECT_AP_FW_STATE(UI_SCREEN_RECOVERY_SELECT);
	assert_int_equal(ui_display(&ui, &prev), VB2_SUCCESS);
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(test_display_ap_fw_state),
		cmocka_unit_test(test_display_error_box),
	};

	return cmocka_run_group_tests(tests, NULL, NULL);
}
