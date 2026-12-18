#pragma once

struct inode
{
  void *i_private;
};

struct file
{
  struct inode *f_inode;
};

struct file_operations
{
  int (*ioctl)(struct file *, int, unsigned long);
};

int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv);
