#pragma once

#include <stddef.h>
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
