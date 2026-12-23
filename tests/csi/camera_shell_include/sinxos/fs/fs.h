#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <limits.h>

struct file
{
  bool opened;
  off_t offset;
};

int file_open(struct file *, const char *, int, ...);
int file_close(struct file *);
int file_ioctl(struct file *, int, ...);
ssize_t file_read(struct file *, void *, size_t);
