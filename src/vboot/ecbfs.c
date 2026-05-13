// SPDX-License-Identifier: GPL-2.0

/*
 * This file provides a common CBFS wrapper for block storage.
 */

#include <cbfs.h>
#include <ecbfs.h>
#include <libpayload.h>
#include <stdio.h>
#include <string.h>
#include "base/gpt.h"
#include "drivers/storage/blockdev.h"

static const Guid guid_chromeos_firmware = GPT_ENT_TYPE_CHROMEOS_FIRMWARE;
static BlockDev *ecbfs_disk;

ssize_t ecbfs_device_read(void *buf, size_t offset, size_t size)
{
	enum gpt_io_ret ret;

	if (!ecbfs_disk) {
		printf("Extended firmware storage not initialized\n");
		return CB_CBFS_IO;
	}

	if (size == 0)
		return 0;

	ret = gpt_read_partition(ecbfs_disk, NULL, NULL, offset, buf, size);
	if (ret != GPT_IO_SUCCESS) {
		printf("Failed to read extended firmware (offset=%#zx, size=%#zx): %d\n",
		       offset, size, ret);
		return CB_CBFS_IO;
	}

	return size;
}

enum cb_err ecbfs_device_init(const char *ecbfs_area_name, size_t *base_offset_out,
			      size_t *size_out)
{
	struct list_node *devs;
	BlockDev *bdev;

	if (!ecbfs_area_name || !base_offset_out || !size_out) {
		printf("Invalid parameters to %s\n", __func__);
		return CB_ERR_ARG;
	}

	get_all_bdevs(BLOCKDEV_FIXED, &devs);

	list_for_each(bdev, *devs, list_node) {
		GptData *gpt;
		GptEntry *e;

		gpt = alloc_gpt(bdev);
		if (!gpt)
			continue;

		e = gpt_find_partition(gpt, ecbfs_area_name);
		if (e && !memcmp(&e->type, &guid_chromeos_firmware, sizeof(Guid))) {
			*base_offset_out = e->starting_lba * bdev->block_size;
			*size_out = GptGetEntrySizeBytes(gpt, e);
			ecbfs_disk = bdev;
			printf("Found extended firmware '%s' on %s "
			       "(offset: %#zx, size: %#zx)\n",
			       ecbfs_area_name, bdev->name,
			       *base_offset_out, *size_out);
			free_gpt(bdev, gpt);
			return CB_SUCCESS;
		}

		free_gpt(bdev, gpt);
	}

	printf("Failed to locate extended firmware partition '%s'\n", ecbfs_area_name);
	return CB_ERR;
}
