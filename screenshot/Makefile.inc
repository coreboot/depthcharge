# SPDX-License-Identifier: GPL-2.0

# Setup tests/Makefile.common
TEST_PRINT := 1
testobj := $(abspath $(obj)/screenshot)
objutil := $(testobj)/util
objext := $(testobj)/external

include $(src)/tests/Makefile.common

screenshotsrc := $(src)/screenshot
screenshotobj = $(testobj)/screenshot

# Screenshot options
WIDTH ?= 1920
HEIGHT ?= 1080
SCREEN ?= UI_SCREEN_RECOVERY_SELECT
ITEM ?= 0
SUB_MENU_OPEN ?= 0
SUB_ITEM ?= 0
SUB_TRIGGER_FOCUSED ?= 0
HIDDEN_ITEM_MASK ?= 0
ERROR_CODE ?= UI_ERROR_NONE
PAGE ?= 0
# Battery level in percentage; -1 for no battery icon
BATTERY_LEVEL ?= -1
BATTERY_CHARGING ?= 0
LOG ?=
override LOG := \"$(LOG)\"
LOG_FILE ?=
override LOG_FILE := \"$(LOG_FILE)\"

# Unless BMP_PATH is specified, bitmaps are generated from bmpblk.
BMPBLK_SOURCE ?= $(src)/bmpblk
BMPBLK_BOARD ?= screenshot
bmpblk-out := $(testobj)/bmpblk
bmpblk-stamp := $(bmpblk-out)/.stamp
ifeq ($(origin BMP_PATH),undefined)
BMP_PATH := $(bmpblk-out)/$(BMPBLK_BOARD)
screenshot-bmp-deps := $(bmpblk-stamp)
endif
bmp-dir := $(BMP_PATH)
override BMP_PATH := \"$(BMP_PATH)\"

OUTPUT ?= $(screenshotobj)/$(SCREEN).bmp

SCREENSHOT_OPTIONS += WIDTH HEIGHT SCREEN ITEM
SCREENSHOT_OPTIONS += SUB_MENU_OPEN SUB_ITEM SUB_TRIGGER_FOCUSED
SCREENSHOT_OPTIONS += HIDDEN_ITEM_MASK
SCREENSHOT_OPTIONS += ERROR_CODE PAGE LOG LOG_FILE BMP_PATH
SCREENSHOT_OPTIONS += BATTERY_LEVEL BATTERY_CHARGING

$(foreach opt, $(SCREENSHOT_OPTIONS), \
	$(eval UI_FLAGS += -D__$(opt)__=$($(opt))))

mainsrc := screenshot/main.c
archivesrc := screenshot/archive.c

ui-common-srcs := screenshot/mocks/boot/payload.c
ui-common-srcs += screenshot/mocks/cbmem_console.c
ui-common-srcs += screenshot/stubs/android_misc.c
ui-common-srcs += screenshot/stubs/beep.c
ui-common-srcs += screenshot/stubs/blockdev.c
ui-common-srcs += screenshot/stubs/cache.c
ui-common-srcs += screenshot/stubs/diag.c
ui-common-srcs += screenshot/stubs/display.c
ui-common-srcs += screenshot/stubs/elog.c
ui-common-srcs += screenshot/stubs/firmware_id.c
ui-common-srcs += screenshot/stubs/gpt.c
ui-common-srcs += screenshot/stubs/input.c
ui-common-srcs += screenshot/stubs/load_kernel.c
ui-common-srcs += screenshot/stubs/vpd_util.c
ui-common-srcs += src/debug/stubs.c
ui-common-srcs += src/fastboot/fastboot_stubs.c
ui-common-srcs += src/vboot/ui/battery.c
ui-common-srcs += src/vboot/ui/bitmap.c
ui-common-srcs += src/vboot/ui/display.c
ui-common-srcs += src/vboot/ui/draw.c
ui-common-srcs += src/vboot/ui/fastboot_log.c
ui-common-srcs += src/vboot/ui/layout.c
ui-common-srcs += src/vboot/ui/layout_android.c
ui-common-srcs += src/vboot/ui/log.c
ui-common-srcs += src/vboot/ui/loop.c
ui-common-srcs += src/vboot/ui/menu.c
ui-common-srcs += src/vboot/ui/navigation.c
ui-common-srcs += src/vboot/ui/screens.c

screenshot-srcs += $(mainsrc)
screenshot-srcs += $(archivesrc)
screenshot-srcs += screenshot/mocks/vb2api.c
screenshot-srcs += $(ui-common-srcs)

screenshot-srcobjs := $(addprefix $(screenshotobj)/, \
	$(patsubst %.c,%.o,$(filter src/%,$(screenshot-srcs))))

screenshot-objs := $(addprefix $(screenshotobj)/, \
	$(patsubst %.c,%.o,$(screenshot-srcs)))
screenshot-objs += $(addprefix $(screenshotobj)/, \
	$(patsubst %.c,%.o,$(default_mocks-srcs)))
$(screenshot-objs): TEST_CFLAGS += $(UI_FLAGS)

# Always rebuild force-srcs as screenshot options (such as SCREEN) might change.
force-srcs := $(mainsrc)
force-objs := $(addprefix $(screenshotobj)/,$(patsubst %.c,%.o,$(force-srcs)))
.FORCE:
$(force-objs): .FORCE

screenshot-mocks += cbmem_console_snapshot
screenshot-mocks += vb2api_diagnostic_ui_enabled
screenshot-mocks += vb2api_gbb_get_flags
screenshot-mocks += vb2api_gbb_read_hwid

# Host RO/RW UI asset validator
VALIDATE_DETACHABLE ?= 0
VALIDATE_PP_KEYBOARD ?= 1

ifeq ($(filter 0 1,$(VALIDATE_DETACHABLE)),)
$(error VALIDATE_DETACHABLE must be 0 or 1 (got '$(VALIDATE_DETACHABLE)'))
endif
ifeq ($(filter 0 1,$(VALIDATE_PP_KEYBOARD)),)
$(error VALIDATE_PP_KEYBOARD must be 0 or 1 (got '$(VALIDATE_PP_KEYBOARD)'))
endif

validateobj = $(testobj)/validate
validate-srcs += screenshot/validate.c
validate-srcs += $(archivesrc)
validate-srcs += $(filter-out screenshot/stubs/load_kernel.c,$(ui-common-srcs))

validate-srcobjs := $(addprefix $(validateobj)/, \
	$(patsubst %.c,%.o,$(filter src/%,$(validate-srcs))))
validate-objs := $(addprefix $(validateobj)/, \
	$(patsubst %.c,%.o,$(validate-srcs)))
validate-objs += $(addprefix $(validateobj)/, \
	$(patsubst %.c,%.o,$(filter-out tests/mocks/libpayload/console.c,$(default_mocks-srcs))))

validate-config := CONFIG_DETACHABLE=$(VALIDATE_DETACHABLE)
validate-config += CONFIG_PHYSICAL_PRESENCE_KEYBOARD=$(VALIDATE_PP_KEYBOARD)

validate-mocks += cbmem_console_snapshot
validate-mocks += ui_is_battery_low
validate-mocks += vb2api_diagnostic_ui_enabled
validate-mocks += vb2api_gbb_get_flags
validate-mocks += vb2api_gbb_read_hwid

# Files that should not include libpayload headers (such as stdio.h)
syslibc_srcs := screenshot/io.c
syslibc_objs := $(addprefix $(screenshotobj)/, \
	$(patsubst %.c,%.o,$(syslibc_srcs)))

$(syslibc_objs): $(screenshotobj)/%.o: %.c
	@printf "    CC       $(subst $(screenshotobj)/,,$@)\n"
	mkdir -p $(dir $@)
	$(HOSTCC) $(HOSTCFLAGS) -Wall -Werror -Wstrict-prototypes \
		-ffunction-sections -fdata-sections \
		-MMD -MF $(basename $@).d -MT $@ -c $< -o $@

screenshot-bin := $(screenshotobj)/run
$(screenshot-bin): $(syslibc_objs)

$(eval $(call TEST_CC_template,screenshot))

validate-bin := $(validateobj)/run
$(validate-bin): $(syslibc_objs)

$(eval $(call TEST_CC_template,validate))

validate-config-stamp := $(validateobj)/.config.stamp
$(validate-config-stamp): .FORCE
	@mkdir -p $(dir $@)
	@printf '%s\n%s\n' "$(validate-config)" "$(validate-mocks)" > $@.tmp
	@if cmp -s $@ $@.tmp; then rm -f $@.tmp; else mv $@.tmp $@; fi

$(validate-libpayload): $(validate-config-stamp)
$(validate-config-file): $(validate-config-stamp)

DEPENDENCIES += $(addsuffix .d,$(basename $(screenshot-objs) $(validate-objs) $(syslibc_objs)))
-include $(DEPENDENCIES)

OUTPUT_RAW := $(screenshotobj)/$(notdir $(basename $(OUTPUT))).raw

.PHONY: screenshot validate-screenshot test-screenshot clean-screenshot

bmpblk-srcs := $(shell find $(BMPBLK_SOURCE) \
	\( -name build -o -name '.*' -o -name __pycache__ \) -prune -o \
	-type f -print 2>/dev/null)

$(bmpblk-stamp): $(bmpblk-srcs)
	@if [ ! -d "$(BMPBLK_SOURCE)" ]; then \
		echo "bmpblk not found in $(BMPBLK_SOURCE);" \
			"please set BMPBLK_SOURCE or BMP_PATH" >&2; \
		exit 1; \
	fi
	rm -rf $(bmpblk-out)
	$(MAKE) -C $(BMPBLK_SOURCE) BOARD=$(BMPBLK_BOARD) LOCALES=en \
		OUTPUT=$(bmpblk-out)
	touch $@

validate-screenshot: $(validate-bin)

screenshot: $(screenshot-bin) $(screenshot-bmp-deps)
	$(screenshot-bin) $(OUTPUT_RAW)
	$(screenshotsrc)/raw2bmp.py $(WIDTH) $(HEIGHT) $(OUTPUT_RAW) $(OUTPUT)
	@echo Screenshot saved to $(OUTPUT)

test-screenshot: screenshot validate-screenshot
	$(validate-bin) --ro-dir "$(bmp-dir)" --rw-dir "$(bmp-dir)"
	$(MAKE) screenshot
	$(MAKE) screenshot SCREEN=UI_SCREEN_FIRMWARE_SYNC
	$(MAKE) screenshot SCREEN=UI_SCREEN_DEBUG_INFO
	$(MAKE) screenshot SCREEN=UI_SCREEN_DEVELOPER_MODE ERROR_CODE=UI_ERROR_TO_NORM_NOT_ALLOWED
	$(MAKE) screenshot SCREEN=UI_SCREEN_DEVELOPER_SELECT_ALTFW ITEM=1
	$(MAKE) screenshot SCREEN=UI_SCREEN_RECOVERY_SELECT ITEM=0 SUB_MENU_OPEN=1 SUB_ITEM=0
	$(MAKE) screenshot SCREEN=UI_SCREEN_RECOVERY_SELECT ITEM=3 SUB_MENU_OPEN=1 SUB_ITEM=1 \
		OUTPUT=$(screenshotobj)/UI_SCREEN_RECOVERY_SELECT_advanced_options.bmp
	$(MAKE) screenshot SCREEN=UI_SCREEN_DIAGNOSTICS_MEMORY_QUICK
	$(MAKE) screenshot BATTERY_LEVEL=50 \
		OUTPUT=$(screenshotobj)/UI_SCREEN_RECOVERY_SELECT_battery.bmp

clean-screenshot:
	rm -rf $(testobj)
