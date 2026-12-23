#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

struct geometry
{
  bool geo_available;
  bool geo_mediachanged;
  bool geo_writeenabled;
  uint64_t geo_nsectors;
  uint32_t geo_sectorsize;
};

struct inode;

struct block_operations
{
  long (*read)(struct inode *, unsigned char *, uint32_t, unsigned int);
  long (*write)(struct inode *, const unsigned char *, uint32_t,
                unsigned int);
  int (*geometry)(struct inode *, struct geometry *);
};

struct inode
{
  struct block_operations *i_bops;
  union
  {
    struct block_operations *i_bops;
  } u;
};

int open_blockdriver(const char *, int, struct inode **);
int close_blockdriver(struct inode *);
