// SPDX-License-Identifier: GPL-2.0

#include <tests/test.h>

#include "drivers/ec/cros/commands.h"
#include "drivers/ec/cros/ec.h"

static CrosEc mock_ec;

CrosEc *cros_ec_get(void)
{
	return &mock_ec;
}

int ec_command(CrosEc *me, int cmd, int cmd_version, const void *dout,
	       int dout_len, void *din, int din_len)
{
	assert_ptr_equal(me, &mock_ec);
	check_expected(cmd);
	check_expected(cmd_version);
	check_expected(dout_len);
	check_expected_ptr(dout);
	assert_null(din);
	assert_int_equal(din_len, 0);
	return mock_type(int);
}

static void expect_ap_fw_state(int ver, const void *params, size_t size, int rv)
{
	expect_value(ec_command, cmd, EC_CMD_AP_FW_STATE);
	expect_value(ec_command, cmd_version, ver);
	expect_value(ec_command, dout_len, size);
	expect_memory(ec_command, dout, params, size);
	will_return(ec_command, rv);
}

static void test_set_ap_fw_state(void **state)
{
	const uint32_t words[] = { 0x200, 0x10 };
	const struct ec_params_ap_fw_state_v1 v1 = {
		.len = ARRAY_SIZE(words),
		.words = { 0x200, 0x10 },
	};
	const struct ec_params_ap_fw_state v0 = { .state = 0x200 };

	/* Invalid arguments. */
	assert_int_equal(cros_ec_set_ap_fw_state(NULL, 1), -1);
	assert_int_equal(cros_ec_set_ap_fw_state(words, 0), -1);
	assert_int_equal(
		cros_ec_set_ap_fw_state(words, EC_AP_FW_STATE_MAX_WORDS + 1),
		-1);

	/* v1 success and non-version error (no fallback). */
	expect_ap_fw_state(1, &v1, sizeof(v1), 0);
	assert_int_equal(cros_ec_set_ap_fw_state(words, ARRAY_SIZE(words)), 0);

	expect_ap_fw_state(1, &v1, sizeof(v1), -EC_RES_INVALID_COMMAND);
	assert_int_equal(cros_ec_set_ap_fw_state(words, ARRAY_SIZE(words)), -1);

	/* -EC_RES_INVALID_VERSION latches v0 fallback. */
	expect_ap_fw_state(1, &v1, sizeof(v1), -EC_RES_INVALID_VERSION);
	expect_ap_fw_state(0, &v0, sizeof(v0), 0);
	assert_int_equal(cros_ec_set_ap_fw_state(words, ARRAY_SIZE(words)), 0);

	/* Subsequent calls send v0 directly. */
	expect_ap_fw_state(0, &v0, sizeof(v0), 0);
	assert_int_equal(cros_ec_set_ap_fw_state(words, ARRAY_SIZE(words)), 0);

	expect_ap_fw_state(0, &v0, sizeof(v0), -EC_RES_ERROR);
	assert_int_equal(cros_ec_set_ap_fw_state(words, ARRAY_SIZE(words)), -1);
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(test_set_ap_fw_state),
	};

	return cmocka_run_group_tests(tests, NULL, NULL);
}
