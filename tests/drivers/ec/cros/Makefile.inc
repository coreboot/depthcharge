# SPDX-License-Identifier: GPL-2.0

tests-y += ec-test

ec-test-srcs += src/drivers/ec/cros/ec.c
ec-test-srcs += tests/drivers/ec/cros/ec-test.c
ec-test-mocks += cros_ec_get ec_command timer_us ndelay
ec-test-config += CONFIG_DRIVER_EC_CROS_DELAY_AFTER_EC_REBOOT_MS=50
