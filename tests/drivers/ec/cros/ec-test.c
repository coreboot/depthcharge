// SPDX-License-Identifier: GPL-2.0

#include <libpayload.h>
#include <tests/test.h>

#include "drivers/ec/cros/commands.h"
#include "drivers/ec/cros/ec.h"
#include "drivers/ec/vboot_auxfw.h"

static CrosEc mock_ec;
static uint64_t mock_timer_us;

CrosEc *cros_ec_get(void)
{
	return &mock_ec;
}

uint64_t timer_us(uint64_t base)
{
	return mock_timer_us - base;
}

void ndelay(uint64_t n)
{
	mock_timer_us += n / NSECS_PER_USEC;
}

void register_vboot_auxfw(const VbootAuxfwOps *auxfw)
{
	check_expected_ptr(auxfw);
}

int ec_command(CrosEc *me, int cmd, int cmd_version, const void *dout,
	       int dout_len, void *din, int din_len)
{
	const void *resp;
	int rv;

	assert_ptr_equal(me, &mock_ec);
	check_expected(cmd);
	check_expected(cmd_version);
	check_expected(dout_len);
	check_expected_ptr(dout);
	check_expected(din_len);
	rv = mock_type(int);
	if (din_len > 0) {
		assert_non_null(din);
		resp = mock_ptr_type(const void *);
		if (resp && rv > 0)
			memcpy(din, resp, MIN(rv, din_len));
	} else {
		assert_null(din);
	}
	return rv;
}

static void expect_ap_fw_state(int ver, const void *params, size_t size, int rv)
{
	expect_value(ec_command, cmd, EC_CMD_AP_FW_STATE);
	expect_value(ec_command, cmd_version, ver);
	expect_value(ec_command, dout_len, size);
	expect_memory(ec_command, dout, params, size);
	expect_value(ec_command, din_len, 0);
	will_return(ec_command, rv);
}

static void expect_usb_pd_ports(const struct ec_response_usb_pd_ports *resp)
{
	expect_value(ec_command, cmd, EC_CMD_USB_PD_PORTS);
	expect_value(ec_command, cmd_version, 0);
	expect_value(ec_command, dout_len, 0);
	expect_value(ec_command, dout, NULL);
	expect_value(ec_command, din_len, sizeof(*resp));
	will_return(ec_command, sizeof(*resp));
	will_return(ec_command, resp);
}

static void expect_pd_chip_info_versions(
	const struct ec_response_get_cmd_versions *resp, int rv)
{
	static const struct ec_params_get_cmd_versions_v1 ver_p = {
		.cmd = EC_CMD_PD_CHIP_INFO,
	};

	expect_value(ec_command, cmd, EC_CMD_GET_CMD_VERSIONS);
	expect_value(ec_command, cmd_version, 1);
	expect_value(ec_command, dout_len, sizeof(ver_p));
	expect_memory(ec_command, dout, &ver_p, sizeof(ver_p));
	expect_value(ec_command, din_len, sizeof(*resp));
	will_return(ec_command, rv);
	will_return(ec_command, resp);
}

static void expect_pd_chip_info_cmd(uint8_t port, int cmd_version,
				    const void *resp, size_t din_len, int rv)
{
	static const struct ec_params_pd_chip_info chip_p[3] = {
		{ .port = 0, .live = 0 },
		{ .port = 1, .live = 0 },
		{ .port = 2, .live = 0 },
	};

	assert_true(port < ARRAY_SIZE(chip_p));

	expect_value(ec_command, cmd, EC_CMD_PD_CHIP_INFO);
	expect_value(ec_command, cmd_version, cmd_version);
	expect_value(ec_command, dout_len, sizeof(chip_p[port]));
	expect_memory(ec_command, dout, &chip_p[port], sizeof(chip_p[port]));
	expect_value(ec_command, din_len, din_len);
	will_return(ec_command, rv);
	will_return(ec_command, resp);
}

static void expect_pd_chip_info_v2(uint8_t port,
				   const struct ec_response_pd_chip_info_v2 *resp,
				   int rv)
{
	expect_pd_chip_info_cmd(port, 2, resp, sizeof(*resp), rv);
}

static VbootAuxfwOps mock_auxfw_ops[3];

static const VbootAuxfwOps *
mock_new_auxfw_ops(struct ec_response_pd_chip_info_v2 *chip, uint8_t ec_pd_id)
{
	assert_true(ec_pd_id < ARRAY_SIZE(mock_auxfw_ops));
	assert_int_equal(chip->vendor_id, 0x18d1);
	assert_int_equal(chip->product_id, 0x5065);
	check_expected(chip->fw_update_flags);
	return &mock_auxfw_ops[ec_pd_id];
}

static CrosEcAuxfwChipInfo mock_auxfw_chip = {
	.vid = 0x18d1,
	.pid = 0x5065,
	.new_chip_aux_fw_ops = mock_new_auxfw_ops,
};

static int setup_auxfw_probe(void **state)
{
	mock_timer_us = 0;
	memset(&ec_aux_fw_chip_list, 0, sizeof(ec_aux_fw_chip_list));
	memset(&mock_auxfw_chip.list_node, 0,
	       sizeof(mock_auxfw_chip.list_node));
	list_insert_after(&mock_auxfw_chip.list_node, &ec_aux_fw_chip_list);
	return 0;
}

static int teardown_auxfw_probe(void **state)
{
	mock_timer_us = 0;
	memset(&ec_aux_fw_chip_list, 0, sizeof(ec_aux_fw_chip_list));
	memset(&mock_auxfw_chip.list_node, 0,
	       sizeof(mock_auxfw_chip.list_node));
	return 0;
}

static void test_probe_aux_fw_chips_busy_retry(void **state)
{
	static const struct ec_response_usb_pd_ports ports = { .num_ports = 2 };
	static const struct ec_response_get_cmd_versions ver_v2 = {
		.version_mask = EC_VER_MASK(2),
	};
	static const struct ec_response_pd_chip_info_v2 chip = {
		.vendor_id = 0x18d1,
		.product_id = 0x5065,
	};

	expect_usb_pd_ports(&ports);
	expect_pd_chip_info_versions(&ver_v2, sizeof(ver_v2));

	/* Port 0 succeeds immediately without extra delay. */
	expect_pd_chip_info_v2(0, &chip, sizeof(chip));
	expect_value(mock_new_auxfw_ops, chip->fw_update_flags, 0);
	expect_value(register_vboot_auxfw, auxfw, &mock_auxfw_ops[0]);

	/* Port 1 returns EC_RES_BUSY for 26 polls (5.2s), then succeeds. */
	for (int i = 0; i < 26; i++)
		expect_pd_chip_info_v2(1, NULL, -EC_RES_BUSY);
	expect_pd_chip_info_v2(1, &chip, sizeof(chip));
	expect_value(mock_new_auxfw_ops, chip->fw_update_flags, 0);
	expect_value(register_vboot_auxfw, auxfw, &mock_auxfw_ops[1]);

	cros_ec_probe_aux_fw_chips();
	assert_int_equal(mock_timer_us, 26ULL * 200 * USECS_PER_MSEC);
}

static void test_probe_aux_fw_chips_shared_timeout(void **state)
{
	static const struct ec_response_usb_pd_ports ports = { .num_ports = 3 };
	static const struct ec_response_get_cmd_versions ver_v2 = {
		.version_mask = EC_VER_MASK(2),
	};
	static const struct ec_response_pd_chip_info_v2 chip = {
		.vendor_id = 0x18d1,
		.product_id = 0x5065,
	};

	expect_usb_pd_ports(&ports);
	expect_pd_chip_info_versions(&ver_v2, sizeof(ver_v2));

	/* Port 0 exhausts the shared 7000ms budget (1 initial + 35 retries). */
	for (int i = 0; i < 36; i++)
		expect_pd_chip_info_v2(0, NULL, -EC_RES_BUSY);

	/* Port 1 is also busy: gets 1 probe and exits with 0 extra delay. */
	expect_pd_chip_info_v2(1, NULL, -EC_RES_BUSY);

	/* Port 2 is healthy: gets probed once and registers with 0 extra delay. */
	expect_pd_chip_info_v2(2, &chip, sizeof(chip));
	expect_value(mock_new_auxfw_ops, chip->fw_update_flags, 0);
	expect_value(register_vboot_auxfw, auxfw, &mock_auxfw_ops[2]);

	cros_ec_probe_aux_fw_chips();
	assert_int_equal(mock_timer_us, 7000ULL * USECS_PER_MSEC);
}

static void test_probe_aux_fw_chips_boundary_success(void **state)
{
	static const struct ec_response_usb_pd_ports ports = { .num_ports = 1 };
	static const struct ec_response_get_cmd_versions ver_v2 = {
		.version_mask = EC_VER_MASK(2),
	};
	static const struct ec_response_pd_chip_info_v2 chip = {
		.vendor_id = 0x18d1,
		.product_id = 0x5065,
	};

	expect_usb_pd_ports(&ports);
	expect_pd_chip_info_versions(&ver_v2, sizeof(ver_v2));

	/* Succeed on the 36th probe at exactly t = 7000ms. */
	for (int i = 0; i < 35; i++)
		expect_pd_chip_info_v2(0, NULL, -EC_RES_BUSY);
	expect_pd_chip_info_v2(0, &chip, sizeof(chip));
	expect_value(mock_new_auxfw_ops, chip->fw_update_flags, 0);
	expect_value(register_vboot_auxfw, auxfw, &mock_auxfw_ops[0]);

	cros_ec_probe_aux_fw_chips();
	assert_int_equal(mock_timer_us, 7000ULL * USECS_PER_MSEC);
}

static void test_probe_aux_fw_chips_error_and_v0_fallback(void **state)
{
	static const struct ec_response_usb_pd_ports ports = { .num_ports = 2 };
	static const struct ec_response_get_cmd_versions ver_v0 = {
		.version_mask = EC_VER_MASK(0),
	};
	static const struct ec_response_pd_chip_info chip_v0 = {
		.vendor_id = 0x18d1,
		.product_id = 0x5065,
	};

	/* GET_CMD_VERSIONS failure exits immediately without retrying. */
	expect_usb_pd_ports(&ports);
	expect_pd_chip_info_versions(NULL, -EC_RES_BUSY);
	cros_ec_probe_aux_fw_chips();
	assert_int_equal(mock_timer_us, 0);

	expect_usb_pd_ports(&ports);
	expect_pd_chip_info_versions(&ver_v0, sizeof(ver_v0));

	/* Port 0 non-busy error does not retry and does not block Port 1. */
	expect_pd_chip_info_cmd(0, 0, NULL, sizeof(chip_v0),
				-EC_RES_INVALID_PARAM);
	/* Port 1 uses v0 and passes zeroed v2-only fields. */
	expect_pd_chip_info_cmd(1, 0, &chip_v0, sizeof(chip_v0),
				sizeof(chip_v0));
	expect_value(mock_new_auxfw_ops, chip->fw_update_flags, 0);
	expect_value(register_vboot_auxfw, auxfw, &mock_auxfw_ops[1]);

	cros_ec_probe_aux_fw_chips();
	assert_int_equal(mock_timer_us, 0);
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
		cmocka_unit_test_setup_teardown(
			test_probe_aux_fw_chips_busy_retry, setup_auxfw_probe,
			teardown_auxfw_probe),
		cmocka_unit_test_setup_teardown(
			test_probe_aux_fw_chips_shared_timeout,
			setup_auxfw_probe, teardown_auxfw_probe),
		cmocka_unit_test_setup_teardown(
			test_probe_aux_fw_chips_boundary_success,
			setup_auxfw_probe, teardown_auxfw_probe),
		cmocka_unit_test_setup_teardown(
			test_probe_aux_fw_chips_error_and_v0_fallback,
			setup_auxfw_probe, teardown_auxfw_probe),
	};

	return cmocka_run_group_tests(tests, NULL, NULL);
}
