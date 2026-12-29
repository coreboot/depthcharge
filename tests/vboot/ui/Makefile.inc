# SPDX-License-Identifier: GPL-2.0

tests-y += battery-test
tests-y += display-test
tests-y += menu-test
tests-y += menu-detachable-test
tests-y += navigation-test
tests-y += fastboot_log-test
tests-y += log-test
tests-y += loop-test
tests-y += loop-detachable-test
tests-y += screens-test
tests-y += screens-chromeos-test
tests-y += bitmap-test

battery-test-srcs += tests/vboot/ui/battery-test.c
battery-test-srcs += src/vboot/ui/battery.c
battery-test-config += CONFIG_DRIVER_EC_CROS=1

display-test-srcs += tests/vboot/ui/display-test.c
display-test-srcs += src/vboot/ui/display.c
display-test-srcs += tests/mocks/vboot/ui/layout.c
display-test-srcs += tests/stubs/vboot/ui/draw.c
display-test-config += CONFIG_DRIVER_EC_CROS=1

menu-test-srcs += tests/vboot/ui/menu-test.c
menu-test-srcs += tests/vboot/ui/mock_screens.c
menu-test-srcs += src/vboot/ui/menu.c
menu-test-mocks += ui_screen_change

$(call copy-test,menu-test,menu-detachable-test)
menu-detachable-test-config += CONFIG_DETACHABLE=1

navigation-test-srcs += tests/vboot/ui/navigation-test.c
navigation-test-srcs += tests/vboot/ui/mock_screens.c
navigation-test-srcs += src/vboot/ui/navigation.c
navigation-test-srcs += src/vboot/ui/menu.c

loop-test-srcs += tests/vboot/ui/loop-test.c
loop-test-srcs += tests/vboot/ui/mock_screens.c
loop-test-srcs += tests/mocks/ui.c
loop-test-srcs += tests/mocks/ui_callbacks.c
loop-test-srcs += tests/mocks/ui_display.c
loop-test-srcs += tests/mocks/vb2api.c
loop-test-srcs += tests/mocks/vboot/ui/archive.c
loop-test-srcs += tests/mocks/vboot/ui/beep.c
loop-test-srcs += src/vboot/ui/battery.c
loop-test-srcs += src/vboot/ui/navigation.c
loop-test-srcs += src/vboot/ui/menu.c
loop-test-mocks += ui_keyboard_read
loop-test-mocks += vb2api_diagnostic_ui_enabled
loop-test-mocks += vb2api_disable_developer_mode
loop-test-mocks += vb2api_enable_developer_mode
loop-test-mocks += vb2api_gbb_get_flags
loop-test-mocks += vb2api_get_dev_default_boot_target
loop-test-mocks += vb2api_get_locale_id
loop-test-mocks += vb2api_nv_set

$(call copy-test,loop-test,loop-detachable-test)
loop-detachable-test-config += CONFIG_DETACHABLE=1

$(call copy-test,ui-test-common,screens-test)
screens-test-srcs := $(filter-out \
	src/vboot/ui/screens.c \
	tests/stubs/boot/payload.c \
	, $(screens-test-srcs))
screens-test-srcs += tests/vboot/ui/screens-test.c
screens-test-srcs += tests/mocks/boot/payload.c

$(call copy-chromeos-ui-test,screens-test,screens-chromeos-test)

bitmap-test-srcs += tests/vboot/ui/bitmap-test.c
bitmap-test-srcs += src/vboot/ui/bitmap.c

log-test-srcs += tests/vboot/ui/log-test.c
log-test-srcs += src/vboot/ui/log.c

fastboot_log-test-srcs += tests/vboot/ui/fastboot_log-test.c
fastboot_log-test-srcs += src/vboot/ui/fastboot_log.c
