#pragma once
#include <stddef.h>
#include <sys/types.h>
struct file { int opened; };
int file_open(struct file *, const char *, int, ...);
int file_close(struct file *);
int file_ioctl(struct file *, int, unsigned long);
ssize_t file_read(struct file *, void *, size_t);
ssize_t file_write(struct file *, const void *, size_t);
