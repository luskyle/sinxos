/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

struct file
{
  int marker;
};

int file_open(struct file *filep, const char *path, int flags, ...);
int file_ioctl(struct file *filep, int command, unsigned long argument);
int file_close(struct file *filep);
