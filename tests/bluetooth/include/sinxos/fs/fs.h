#pragma once

#include <stddef.h>
#include <sys/types.h>

struct file
{
  int f_oflags;
  off_t f_pos;
  void *f_priv;
};

int file_open(struct file *file, const char *path, int oflags, ...);
ssize_t file_read(struct file *file, void *buffer, size_t length);
ssize_t file_write(struct file *file, const void *buffer, size_t length);
int file_fsync(struct file *file);
int file_close(struct file *file);
