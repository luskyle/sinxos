#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <sinxos/sys/types.h>

struct file
{
  bool opened;
};

int file_open(struct file *, const char *, int, ...);
int file_close(struct file *);
int file_ioctl(struct file *, int, unsigned long);
