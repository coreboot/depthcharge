// SPDX-License-Identifier: GPL-2.0

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include "io.h"

int get_file_size(const char *path, size_t *size_out)
{
	struct stat st;

	if (size_out)
		*size_out = 0;

	if (stat(path, &st) != 0)
		return errno == ENOENT ? -1 : -2;

	if (!S_ISREG(st.st_mode) || st.st_size < 0)
		return -2;

	if (size_out)
		*size_out = (size_t)st.st_size;
	return 0;
}

size_t read_file(void *buffer, size_t size, const char *path)
{
	size_t ret;
	FILE *fp = fopen(path, "rb");

	if (!fp) {
		printf("ERROR: Unable to open %s\n", path);
		return 0;
	}
	ret = fread(buffer, 1, size, fp);
	fclose(fp);
	return ret;
}

size_t write_file(const void *buffer, size_t size, const char *path)
{
	size_t ret;
	FILE *fp = fopen(path, "wb");

	if (!fp) {
		printf("ERROR: Unable to open %s\n", path);
		return 0;
	}
	ret = fwrite(buffer, 1, size, fp);
	fclose(fp);
	return ret;
}

int host_dir_exists(const char *path)
{
	struct stat st;

	return path && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static void write_all(int fd, const char *buffer, size_t size)
{
	while (size > 0) {
		ssize_t written = write(fd, buffer, size);

		if (written < 0) {
			if (errno == EINTR)
				continue;
			return;
		}
		if (written == 0)
			return;
		buffer += written;
		size -= (size_t)written;
	}
}

void host_write_stdout(const char *buffer, size_t size)
{
	write_all(STDOUT_FILENO, buffer, size);
}

void host_write_stderr(const char *buffer, size_t size)
{
	write_all(STDERR_FILENO, buffer, size);
}
