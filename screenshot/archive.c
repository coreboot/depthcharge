// SPDX-License-Identifier: GPL-2.0

#include <libpayload.h>
#include <lp_vboot.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vb2_api.h>

#include "archive.h"
#include "io.h"
#include "vboot/ui.h"

#define PATH_MAX_LEN 4096
#define CACHE_BUCKETS 64

struct locale_data {
	uint32_t count;
	struct ui_locale locales[256];
	char *buf;
	bool initialized;
};

struct bitmap_cache_entry {
	struct bitmap_cache_entry *next;
	char *path;
	unsigned char *data;
	size_t size;
};

static const char *g_ro_dir;
static const char *g_rw_dir;
static struct locale_data g_locales;
static struct bitmap_cache_entry *g_generic_cache[CACHE_BUCKETS];
static struct bitmap_cache_entry *g_locale_cache[CACHE_BUCKETS];
static char g_cached_locale[UI_LOCALE_CODE_MAX_LEN + 1];

static uint32_t hash_path(const char *path)
{
	uint32_t hash = 5381;

	while (*path)
		hash = hash * 33u + (unsigned char)*path++;
	return hash % CACHE_BUCKETS;
}

static void clear_bitmap_cache(struct bitmap_cache_entry **buckets)
{
	for (size_t i = 0; i < CACHE_BUCKETS; i++) {
		struct bitmap_cache_entry *entry = buckets[i];

		while (entry) {
			struct bitmap_cache_entry *next = entry->next;

			free(entry->path);
			free(entry->data);
			free(entry);
			entry = next;
		}
		buckets[i] = NULL;
	}
}

void screenshot_archive_clear_cache(void)
{
	clear_bitmap_cache(g_generic_cache);
	clear_bitmap_cache(g_locale_cache);
	g_cached_locale[0] = '\0';
	free(g_locales.buf);
	memset(&g_locales, 0, sizeof(g_locales));
}

void screenshot_archive_set_dirs(const char *ro_dir, const char *rw_dir)
{
	screenshot_archive_clear_cache();
	g_ro_dir = ro_dir;
	g_rw_dir = rw_dir;
}

static const struct locale_data *get_locale_data(void)
{
	char path[PATH_MAX_LEN];
	size_t size = 0;
	char *buf, *loc;
	int n;

	if (g_locales.initialized)
		return &g_locales;

	if (!g_ro_dir) {
		UI_ERROR("Archive RO directory not set\n");
		return NULL;
	}

	n = snprintf(path, sizeof(path), "%s/locales", g_ro_dir);
	if (n < 0 || (size_t)n >= sizeof(path)) {
		UI_ERROR("Locales path too long\n");
		return NULL;
	}

	if (get_file_size(path, &size) != 0 || size == 0) {
		UI_ERROR("Locale list not found: %s\n", path);
		return NULL;
	}

	buf = malloc(size + 1);
	if (!buf) {
		UI_ERROR("Out of memory reading %s\n", path);
		return NULL;
	}

	if (read_file(buf, size, path) != size) {
		UI_ERROR("Failed to read %s\n", path);
		free(buf);
		return NULL;
	}
	buf[size] = '\0';

	g_locales.count = 0;
	loc = buf;
	while (loc && loc - buf < (ptrdiff_t)size &&
	       g_locales.count < ARRAY_SIZE(g_locales.locales)) {
		char *line = strsep(&loc, "\n");
		const char *code, *rtl;
		struct ui_locale *info;
		size_t line_len;

		if (!line)
			break;
		line_len = strlen(line);
		if (line_len > 0 && line[line_len - 1] == '\r')
			line[--line_len] = '\0';
		if (line_len == 0)
			break;

		code = strsep(&line, ",");
		if (!code || !strlen(code)) {
			UI_WARN("Unable to parse code from line\n");
			continue;
		}
		if (strlen(code) > UI_LOCALE_CODE_MAX_LEN) {
			UI_WARN("Locale code %s longer than %d, skipping\n",
				code, UI_LOCALE_CODE_MAX_LEN);
			continue;
		}
		rtl = strsep(&line, ",");
		if (!rtl || !strlen(rtl)) {
			UI_WARN("Unable to parse rtl for locale %s\n", code);
			continue;
		}

		info = &g_locales.locales[g_locales.count];
		info->id = g_locales.count;
		info->code = code;
		info->rtl = !strcmp(rtl, "1") ? 1 : 0;
		g_locales.count++;
	}

	if (g_locales.count == 0) {
		UI_ERROR("No locale found in %s\n", path);
		free(buf);
		return NULL;
	}

	g_locales.buf = buf;
	g_locales.initialized = true;
	return &g_locales;
}

vb2_error_t ui_get_locale_info(uint32_t locale_id,
			       struct ui_locale const **locale)
{
	const struct locale_data *locale_data = get_locale_data();

	if (!locale_data)
		return VB2_ERROR_UI_INVALID_ARCHIVE;

	if (locale_id >= locale_data->count) {
		UI_ERROR("Unsupported locale %u\n", locale_id);
		return VB2_ERROR_UI_INVALID_LOCALE;
	}

	*locale = &locale_data->locales[locale_id];
	return VB2_SUCCESS;
}

uint32_t ui_get_locale_count(void)
{
	const struct locale_data *locale_data = get_locale_data();

	if (!locale_data)
		return 0;

	return locale_data->count;
}

static vb2_error_t load_cached_bitmap(struct bitmap_cache_entry **buckets,
				      const char *path, bool allow_missing,
				      struct ui_bitmap *bitmap)
{
	uint32_t bucket = hash_path(path);
	struct bitmap_cache_entry *entry;
	size_t size = 0;
	size_t path_len, read_size;
	unsigned char *buffer;
	char *path_copy;
	int ret;

	for (entry = buckets[bucket]; entry; entry = entry->next) {
		if (!strcmp(entry->path, path)) {
			bitmap->data = entry->data;
			bitmap->size = entry->size;
			return VB2_SUCCESS;
		}
	}

	bitmap->data = NULL;
	bitmap->size = 0;

	ret = get_file_size(path, &size);
	if (ret == -1) {
		if (!allow_missing)
			UI_ERROR("File '%s' not found\n", path);
		return VB2_ERROR_UI_MISSING_IMAGE;
	}
	if (ret != 0 || size == 0) {
		UI_ERROR("Invalid file '%s' (ret=%d, size=%zu)\n",
			 path, ret, size);
		return VB2_ERROR_UI_INVALID_ARCHIVE;
	}

	path_len = strlen(path);
	entry = malloc(sizeof(*entry));
	path_copy = malloc(path_len + 1);
	buffer = malloc(size);
	if (!entry || !path_copy || !buffer) {
		UI_ERROR("Out of memory loading '%s'\n", path);
		free(entry);
		free(path_copy);
		free(buffer);
		return VB2_ERROR_UNKNOWN;
	}

	read_size = read_file(buffer, size, path);
	if (read_size != size) {
		UI_ERROR("Read size %zu != file size %zu for '%s'\n",
			 read_size, size, path);
		free(entry);
		free(path_copy);
		free(buffer);
		return VB2_ERROR_UI_INVALID_ARCHIVE;
	}

	memcpy(path_copy, path, path_len + 1);
	entry->path = path_copy;
	entry->data = buffer;
	entry->size = size;
	entry->next = buckets[bucket];
	buckets[bucket] = entry;

	bitmap->data = buffer;
	bitmap->size = size;
	return VB2_SUCCESS;
}

vb2_error_t ui_load_bitmap(enum ui_archive_type type, const char *file,
			   const char *locale_code, struct ui_bitmap *bitmap)
{
	char path[PATH_MAX_LEN];
	int n;

	if (!g_ro_dir || !file)
		return VB2_ERROR_UI_INVALID_ARCHIVE;

	bitmap->name[UI_BITMAP_FILENAME_MAX_LEN] = '\0';
	strncpy(bitmap->name, file, UI_BITMAP_FILENAME_MAX_LEN);

	switch (type) {
	case UI_ARCHIVE_GENERIC:
		n = snprintf(path, sizeof(path), "%s/%s", g_ro_dir, file);
		if (n < 0 || (size_t)n >= sizeof(path)) {
			UI_ERROR("Path too long for '%s'\n", file);
			return VB2_ERROR_UI_INVALID_ARCHIVE;
		}
		return load_cached_bitmap(g_generic_cache, path, false, bitmap);
	case UI_ARCHIVE_LOCALIZED:
		if (!locale_code)
			return VB2_ERROR_UI_INVALID_LOCALE;
		if (strcmp(g_cached_locale, locale_code)) {
			clear_bitmap_cache(g_locale_cache);
			strncpy(g_cached_locale, locale_code,
				sizeof(g_cached_locale) - 1);
			g_cached_locale[sizeof(g_cached_locale) - 1] = '\0';
		}
		if (g_rw_dir &&
		    !(vboot_get_context()->flags & VB2_CONTEXT_RECOVERY_MODE)) {
			vb2_error_t rv;

			n = snprintf(path, sizeof(path), "%s/locale/rw/%s/%s",
				     g_rw_dir, locale_code, file);
			if (n < 0 || (size_t)n >= sizeof(path)) {
				UI_ERROR("Path too long for '%s'\n", file);
				return VB2_ERROR_UI_INVALID_ARCHIVE;
			}
			rv = load_cached_bitmap(g_locale_cache, path, true,
						bitmap);
			if (rv != VB2_ERROR_UI_MISSING_IMAGE)
				return rv;
		}
		n = snprintf(path, sizeof(path), "%s/locale/ro/%s/%s",
			     g_ro_dir, locale_code, file);
		if (n < 0 || (size_t)n >= sizeof(path)) {
			UI_ERROR("Path too long for '%s'\n", file);
			return VB2_ERROR_UI_INVALID_ARCHIVE;
		}
		return load_cached_bitmap(g_locale_cache, path, false, bitmap);
	case UI_ARCHIVE_FONT:
		n = snprintf(path, sizeof(path), "%s/glyph/%s", g_ro_dir, file);
		if (n < 0 || (size_t)n >= sizeof(path)) {
			UI_ERROR("Path too long for '%s'\n", file);
			return VB2_ERROR_UI_INVALID_ARCHIVE;
		}
		return load_cached_bitmap(g_generic_cache, path, false, bitmap);
	default:
		return VB2_ERROR_UI_INVALID_ARCHIVE;
	}
}
