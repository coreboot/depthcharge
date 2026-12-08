/*
 * Copyright 2013 Google LLC
 *
 * See file CREDITS for list of people who contributed to this
 * project.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#include <arch/msr.h>
#include <assert.h>
#include <libpayload.h>

#include "arch/post_code.h"
#include "arch/x86/boot.h"
#include "arch/x86/cpu.h"
#include "base/cleanup_funcs.h"
#include "base/init_funcs.h"
#include "base/timestamp.h"
#include "boot/android_bootconfig_params.h"
#include "vboot/boot.h"

#define APM_CNT                0xb2
#define APM_CNT_FINALIZE       0xcb
#define APM_CNT_LEGACY         0xcc
#define APM_CNT_SMM_DISABLE    0xcd

static void * const ParamsBuff = (void *)(uintptr_t)0x1000;
static void * const CmdLineBuff = (void *)(uintptr_t)0x2000;

static const uint32_t KernelV2Magic = 0x53726448;
static const uint16_t MinProtocol = 0x0202;

static uint32_t lb_mem_type_to_e820(uint32_t lb_mem_type) {
	switch(lb_mem_type) {
	case 1: /* LB_MEM_RAM */
		return E820_RAM;
	case 2: /* LB_MEM_RESERVED */
		return E820_RESERVED;
	case 3: /* LB_MEM_ACPI */
		return E820_ACPI;
	case 4: /* LB_MEM_NVS */
		return E820_NVS;
	case 5: /* LB_MEM_UNUSABLE */
		return E820_UNUSABLE;
	case 6: /* LB_MEM_VENDOR_RSVD */
		return E820_RESERVED;
	case 16: /* LB_MEM_TABLE */
		return E820_RESERVED;
	default:
		printf("ERROR: Unknown lb mem type: %u\n", lb_mem_type);
		return E820_RESERVED;
	}
}

void boot_x86_linux_jump(void *entry, void *params) __attribute__((noreturn));

int boot_x86_linux(struct boot_info *bi)
{
	struct boot_params *boot_params = bi->params;
	char *cmd_line = bi->cmd_line;
	void *entry = bi->kernel;

	// Move the boot_params structure and the command line to where Linux
	// suggests and to where they'll be safe from being trampled by the
	// kernel as it's decompressed.
	assert((uint8_t *)CmdLineBuff - (uint8_t *)ParamsBuff >=
		sizeof(*boot_params));
	memcpy(ParamsBuff, boot_params, sizeof(*boot_params));
	boot_params = ParamsBuff;
	strcpy(CmdLineBuff, cmd_line);
	cmd_line = CmdLineBuff;

	struct setup_header *hdr = &boot_params->hdr;

	if (hdr->header != KernelV2Magic || hdr->version < MinProtocol) {
		printf("Boot protocol is too old.\n");
		return 1;
	}

	unsigned num_entries = MIN(lib_sysinfo.n_memranges,
				   ARRAY_SIZE(boot_params->e820_map));
	if (num_entries < lib_sysinfo.n_memranges) {
		printf("Warning: Limiting e820 map to %d entries.\n",
			num_entries);
	}
	boot_params->e820_entries = num_entries;

	int i;
	for (i = 0; i < num_entries; i++) {
		struct memrange *memrange = &lib_sysinfo.memrange[i];
		struct e820entry *e820_entry = &boot_params->e820_map[i];

		e820_entry->addr = memrange->base;
		e820_entry->size = memrange->size;
		e820_entry->type = lb_mem_type_to_e820(memrange->type);
	}

	// Loader type is undefined.
	hdr->type_of_loader = 0xFF;

	// Don't reload the data/code segments.
	hdr->loadflags |= KEEP_SEGMENTS;

	hdr->cmd_line_ptr = (uintptr_t)cmd_line;

	run_cleanup_funcs(CleanupOnHandoff);

	if (CONFIG(BOOTCONFIG))
		append_android_bootconfig_boottime(bi);

	puts("\nStarting kernel ...\n\n");
	timestamp_add_now(TS_START_KERNEL);
	post_code(POST_CODE_START_KERNEL);

	if (CONFIG(ARCH_X86_64)) {
		if (!(hdr->xloadflags & XLF_KERNEL_64)) {
			printf("Kernel is not 64-bit bootable.\n");
			return 1;
		}
		entry += 0x200;
	}

	boot_x86_linux_jump(entry, boot_params);

	return 0;
}

static int x86_mtrr_cleanup(struct CleanupFunc *cleanup, CleanupType type)
{
	/*
	 * Un-cache the ROM so the kernel has one more MTRR available.
	 * coreboot should have assigned this to the top available variable
	 * MTRR.
	 */
	uint8_t top_mtrr = (_rdmsr(MTRRcap_MSR) & 0xff) - 1;
	uint8_t top_type = _rdmsr(MTRRphysBase_MSR(top_mtrr)) & 0xff;

	// Make sure this MTRR is the correct Write-Protected type.
	if (top_type == MTRR_TYPE_WP) {
		disable_cache();
		_wrmsr(MTRRphysBase_MSR(top_mtrr), 0);
		_wrmsr(MTRRphysMask_MSR(top_mtrr), 0);
		enable_cache();
	}
	return 0;
}

static int x86_mtrr_cleanup_install(void)
{
	static CleanupFunc dev =
	{
		&x86_mtrr_cleanup,
		CleanupOnHandoff | CleanupOnLegacy,
		NULL
	};

	list_insert_after(&dev.list_node, &cleanup_funcs);
	return 0;
}

INIT_FUNC(x86_mtrr_cleanup_install);

static int coreboot_finalize(struct CleanupFunc *cleanup, CleanupType type)
{
	// Indicate legacy mode for coreboot fixups
	if (type == CleanupOnLegacy)
		outb(APM_CNT_LEGACY, APM_CNT);

	// Issue SMI to coreboot to lock down ME and registers.
	printf("Finalizing coreboot\n");
	outb(APM_CNT_FINALIZE, APM_CNT);

	if (CONFIG(X86_DISABLE_SMM_ON_HANDOFF)) {
		printf("Disabling and locking SMM before OS handoff\n");
		outb(APM_CNT_SMM_DISABLE, APM_CNT);
	}

	return 0;
}

static int coreboot_finalize_install(void)
{
	static CleanupFunc dev =
	{
		&coreboot_finalize,
		CleanupOnHandoff | CleanupOnLegacy,
		NULL
	};

	list_insert_after(&dev.list_node, &cleanup_funcs);
	return 0;
}

INIT_FUNC(coreboot_finalize_install);
