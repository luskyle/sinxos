#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
struct file { bool opened; };
int file_open(struct file *, const char *, int, ...);
int file_close(struct file *);
ssize_t file_read(struct file *, void *, size_t);
