#pragma once
#include "test_kernel.h"
int file_open(struct file *, const char *, int, ...);
ssize_t file_read(struct file *, void *, size_t);
int file_close(struct file *);
