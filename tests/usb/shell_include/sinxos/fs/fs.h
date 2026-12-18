/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <sys/types.h>
#include <stddef.h>
struct file { int opened; };
int file_open(struct file *, const char *, int, ...);
int file_close(struct file *);
ssize_t file_read(struct file *, void *, size_t);
ssize_t file_write(struct file *, const void *, size_t);
