// SPDX-License-Identifier: GPL-2.0
/* Copyright 2026 Google LLC. */

#include <commonlib/list.h>
#include <libpayload.h>
#include <usb/usb.h>

#include "base/init_funcs.h"
#include "drivers/bus/usb/usb.h"
#include "fastboot/fastboot.h"
#include "fastboot/log.h"
#include "fastboot/usb.h"
#include "tests/test.h"

#include "fastboot/usb.c"

struct list_node generic_usb_drivers;

static GenericUsbDriver *usb_fb_drv;
static hci_t mock_hc;
static device_descriptor_t mock_dd;
static usbdev_t mock_usb_dev;
static GenericUsbDevice mock_gen_dev;

void usb_poll(void)
{
}

void ndelay(uint64_t ns)
{
	check_expected(ns);
}

void fastboot_log_set_active(struct fastboot_log *log)
{
}

void fastboot_handle_packet(struct FastbootOps *fb, void *data, uint64_t len)
{
}

static int mock_usb_control(usbdev_t *dev, direction_t pid, int dr_length,
			    void *devreq, int data_length, u8 *data)
{
	dev_req_t *dr = devreq;

	assert_ptr_equal(dev, &mock_usb_dev);
	check_expected(pid);
	assert_int_equal(dr_length, sizeof(dev_req_t));
	check_expected(dr->bmRequestType);
	check_expected(dr->bRequest);
	check_expected(dr->wValue);
	check_expected(dr->wIndex);
	check_expected(dr->wLength);
	assert_int_equal(data_length, 0);

	return mock_type(int);
}

static int group_setup(void **state)
{
	memset(&generic_usb_drivers, 0, sizeof(generic_usb_drivers));
	assert_int_equal(usb_fastboot_driver_register(), 0);
	usb_fb_drv = container_of(list_first(&generic_usb_drivers),
				  GenericUsbDriver, list_node);
	assert_non_null(usb_fb_drv);

	return 0;
}

static int setup_usb_fb_dev(uint16_t bcd_device)
{
	memset(&mock_hc, 0, sizeof(mock_hc));
	mock_hc.control = mock_usb_control;

	memset(&mock_dd, 0, sizeof(mock_dd));
	mock_dd.idVendor = 0x18d1;
	mock_dd.idProduct = 0x506d;
	mock_dd.bcdDevice = bcd_device;
	mock_dd.iSerialNumber = 0;

	memset(&mock_usb_dev, 0, sizeof(mock_usb_dev));
	mock_usb_dev.controller = &mock_hc;
	mock_usb_dev.descriptor = &mock_dd;
	mock_usb_dev.num_endp = 2;
	mock_usb_dev.endpoints[0].endpoint = 0x89;
	mock_usb_dev.endpoints[0].type = BULK;
	mock_usb_dev.endpoints[0].direction = IN;
	mock_usb_dev.endpoints[1].endpoint = 0x08;
	mock_usb_dev.endpoints[1].type = BULK;
	mock_usb_dev.endpoints[1].direction = OUT;

	memset(&mock_gen_dev, 0, sizeof(mock_gen_dev));
	mock_gen_dev.dev = &mock_usb_dev;
	mock_usb_dev.data = &mock_gen_dev;

	return usb_fb_drv->probe(&mock_gen_dev);
}

static void expect_pl27a1_reset(uint16_t wValue, uint16_t wIndex)
{
	uint8_t req_type = gen_bmRequestType(host_to_device, vendor_type, dev_recp);

	expect_value(ndelay, ns, 20ULL * NSECS_PER_MSEC);
	expect_value(mock_usb_control, pid, OUT);
	expect_value(mock_usb_control, dr->bmRequestType, req_type);
	expect_value(mock_usb_control, dr->bRequest, 0xf8);
	expect_value(mock_usb_control, dr->wValue, wValue);
	expect_value(mock_usb_control, dr->wIndex, wIndex);
	expect_value(mock_usb_control, dr->wLength, 0);
	will_return(mock_usb_control, -4);
}

static void test_usb_release_resets_pl27a1_v2(void **state)
{
	struct FastbootOps *fb;

	assert_int_equal(setup_usb_fb_dev(0x0200), 1);
	fb = fastboot_setup_usb();
	assert_non_null(fb);

	expect_pl27a1_reset(0x27a7, 0x05a7);
	fb->release(fb);

	usb_fb_drv->remove(&mock_gen_dev);
}

static void test_usb_release_resets_pl27a1_v3(void **state)
{
	struct FastbootOps *fb;

	assert_int_equal(setup_usb_fb_dev(0x0300), 1);
	fb = fastboot_setup_usb();
	assert_non_null(fb);

	expect_pl27a1_reset(0x27a1, 0x64f5);
	fb->release(fb);

	usb_fb_drv->remove(&mock_gen_dev);
}

static void test_usb_release_skips_reset_on_v1(void **state)
{
	struct FastbootOps *fb;

	assert_int_equal(setup_usb_fb_dev(0x0100), 1);
	fb = fastboot_setup_usb();
	assert_non_null(fb);

	fb->release(fb);

	usb_fb_drv->remove(&mock_gen_dev);
}

static void test_usb_release_skips_reset_when_disconnected(void **state)
{
	struct FastbootOps *fb;

	assert_int_equal(setup_usb_fb_dev(0x0200), 1);
	fb = fastboot_setup_usb();
	assert_non_null(fb);

	usb_fb_drv->remove(&mock_gen_dev);
	assert_int_equal(fb->state, DISCONNECTED);
	fb->release(fb);
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(test_usb_release_resets_pl27a1_v2),
		cmocka_unit_test(test_usb_release_resets_pl27a1_v3),
		cmocka_unit_test(test_usb_release_skips_reset_on_v1),
		cmocka_unit_test(test_usb_release_skips_reset_when_disconnected),
	};

	return cmocka_run_group_tests(tests, group_setup, NULL);
}
