#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

struct inode
{
  void *i_private;
};

struct file
{
  int f_oflags;
  struct inode *f_inode;
  void *f_priv;
  bool opened;
};

struct file_operations
{
  int (*open)(struct file *);
  int (*close)(struct file *);
  int (*ioctl)(struct file *, int, unsigned long);
  int (*unlink)(struct inode *);
};

int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv);
int unregister_driver(const char *path);
int file_open(struct file *file, const char *path, int flags, ...);
int file_close(struct file *file);
int file_ioctl(struct file *file, int command, unsigned long argument);
