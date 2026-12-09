/* SPDX-License-Identifier: GPL-2.0 */

#ifndef __SCREENSHOT_IO_H__
#define __SCREENSHOT_IO_H__

#include <stddef.h>

int get_file_size(const char *path, size_t *size_out);
size_t read_file(void *buffer, size_t size, const char *path);
size_t write_file(const void *buffer, size_t size, const char *path);
int host_dir_exists(const char *path);
void host_write_stdout(const char *buffer, size_t size);
void host_write_stderr(const char *buffer, size_t size);

#endif /* __SCREENSHOT_IO_H__ */
