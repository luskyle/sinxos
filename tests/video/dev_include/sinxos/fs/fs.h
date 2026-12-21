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
  off_t f_pos;
};

struct file_operations
{
  int (*open)(struct file *);
  int (*close)(struct file *);
  ssize_t (*read)(struct file *, char *, size_t);
  ssize_t (*write)(struct file *, const char *, size_t);
  off_t (*seek)(struct file *, off_t, int);
  int (*ioctl)(struct file *, int, unsigned long);
};

int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv);
int unregister_driver(const char *path);
