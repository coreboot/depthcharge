// SPDX-License-Identifier: GPL-2.0

#include <mocks/payload.h>
#include <tests/test.h>
#include <tests/vboot/common.h>
#include <tests/vboot/context.h>
#include <vboot/ui.h>
#include <vboot/ui/screens.c>

/* Mock functions */
int ui_is_physical_presence_pressed(void)
{
	return 0;
}

/* Tests */
struct ui_context test_ui_ctx;
struct ui_state test_ui_state;

static int setup_ui_context(void **state)
{
	memset(&test_ui_ctx, 0, sizeof(test_ui_ctx));
	memset(&test_ui_state, 0, sizeof(test_ui_state));
	reset_mock_workbuf = 1;
	payload_altfw_head_initialized = 0;

	test_ui_ctx.ctx = vboot_get_context();
	test_ui_ctx.state = &test_ui_state;

	test_ui_ctx.ctx->flags |= VB2_CONTEXT_DEV_BOOT_ALLOWED;
	test_ui_ctx.ctx->flags |= VB2_CONTEXT_DEV_BOOT_EXTERNAL_ALLOWED;

	*state = &test_ui_ctx;
	return 0;
}

static void assert_menu_item_ids_valid(const struct ui_menu *menu,
				       enum ui_menu_item_id parent_id)
{
	size_t i, j;

	for (i = 0; i < menu->num_items; i++) {
		assert_int_not_equal(menu->items[i].id, UI_MENU_ITEM_NONE);
		assert_int_not_equal(menu->items[i].id, parent_id);
		if (menu->items[i].sub_menu)
			assert_menu_item_ids_valid(menu->items[i].sub_menu,
						   menu->items[i].id);
		for (j = i + 1; j < menu->num_items; j++)
			assert_int_not_equal(menu->items[i].id,
					     menu->items[j].id);
	}
}

static void test_language_menu_allocate_once(void **state)
{
	struct ui_context *ui = *state;
	const struct ui_menu *menu;
	const struct ui_menu_item *items;
	size_t i;

	will_return(ui_get_locale_count, 7);

	menu = get_language_menu(ui);
	assert_non_null(menu);
	assert_int_equal(menu->num_items, 7);
	assert_non_null(menu->items);
	items = menu->items;
	for (i = 0; i < menu->num_items; i++)
		assert_int_equal(items[i].id, UI_MENU_ITEM_LOCALE_BASE + i);

	menu = get_language_menu(ui);
	assert_non_null(menu);
	assert_int_equal(menu->num_items, 7);
	assert_ptr_equal(menu->items, items);
}

static void test_language_menu_locale_count_0(void **state)
{
	struct ui_context *ui = *state;
	const struct ui_menu *menu;

	will_return(ui_get_locale_count, 0);
	menu = get_language_menu(ui);
	assert_non_null(menu);
	assert_int_equal(menu->num_items, 1);
	assert_int_equal(menu->items[0].id, UI_MENU_ITEM_LOCALE_BASE);
}

static void test_dev_altfw_action_default_bootloader(void **state)
{

	struct ui_context *ui = *state;

	ui->ctx->flags |= VB2_CONTEXT_DEVELOPER_MODE;
	ui->ctx->flags |= VB2_CONTEXT_DEV_BOOT_ALTFW_ALLOWED;
	expect_value(payload_run_altfw, altfw_id, 0);
	will_return(payload_run_altfw, 0);
	will_return_maybe(payload_get_altfw_count, 2);

	expect_assert_failure(ui_developer_mode_boot_altfw_action(ui));
}

static void test_bootloader_menu_item_ids(void **state)
{
	struct ui_context *ui = *state;
	const struct ui_menu *bootloader_menu;

	will_return(payload_get_altfw_count, 2);
	bootloader_menu = get_bootloader_menu(ui);
	assert_non_null(bootloader_menu);
	assert_int_equal(bootloader_menu->num_items, 6);
	assert_menu_item_ids_valid(bootloader_menu, UI_MENU_ITEM_NONE);
	assert_int_equal(bootloader_menu->items[0].id,
			 UI_MENU_ITEM_LANGUAGE_SELECT);
	assert_int_equal(bootloader_menu->items[1].id,
			 UI_MENU_ITEM_ALTFW_BASE + 1);
	assert_int_equal(bootloader_menu->items[2].id,
			 UI_MENU_ITEM_ALTFW_BASE + 2);
	if (CONFIG(UI_CHROMEOS_STYLE)) {
		assert_int_equal(bootloader_menu->items[1].type,
				 UI_MENU_ITEM_TYPE_H1);
		assert_int_equal(bootloader_menu->items[2].type,
				 UI_MENU_ITEM_TYPE_H1);
		assert_int_equal(bootloader_menu->items[3].id,
				 UI_MENU_ITEM_BACK);
		assert_int_equal(bootloader_menu->items[4].id,
				 UI_MENU_ITEM_ADVANCED_OPTIONS);
	} else {
		assert_int_equal(bootloader_menu->items[1].type,
				 UI_MENU_ITEM_TYPE_LIST);
		assert_int_equal(bootloader_menu->items[2].type,
				 UI_MENU_ITEM_TYPE_LIST);
		assert_int_equal(bootloader_menu->items[3].id,
				 UI_MENU_ITEM_ADVANCED_OPTIONS);
		assert_int_equal(bootloader_menu->items[4].id,
				 UI_MENU_ITEM_BACK);
	}
	assert_int_equal(bootloader_menu->items[5].id, UI_MENU_ITEM_POWER_OFF);
}

static void test_screen_menu_item_ids(void **state)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(screens); i++)
		assert_menu_item_ids_valid(&screens[i]->menu,
					   UI_MENU_ITEM_NONE);
}

#define UI_TEST(test_function_name) \
	cmocka_unit_test_setup(test_function_name, setup_ui_context)

int main(void)
{
	const struct CMUnitTest tests[] = {
		/* Get language menu */
		UI_TEST(test_language_menu_allocate_once),
		UI_TEST(test_language_menu_locale_count_0),
		/* Boot from alternate bootloader */
		UI_TEST(test_dev_altfw_action_default_bootloader),
		/* Menu item IDs */
		UI_TEST(test_bootloader_menu_item_ids),
		UI_TEST(test_screen_menu_item_ids),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
