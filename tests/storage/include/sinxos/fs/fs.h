#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

/* Match this tree's VFS ABI rather than glibc's much wider blksize_t.
 * Prefix aliases to avoid redefining libc's public typedefs.
 */
#ifdef TEST_FS_LARGEFILE
typedef uint64_t test_blkcnt_t;
typedef int64_t test_off_t;
#else
typedef uint32_t test_blkcnt_t;
typedef int32_t test_off_t;
#endif
typedef int16_t test_blksize_t;
#define blkcnt_t test_blkcnt_t
#define blksize_t test_blksize_t
#define off_t test_off_t

struct inode { void *i_private; };
struct geometry
{
  bool geo_available;
  bool geo_mediachanged;
  bool geo_writeenabled;
  blkcnt_t geo_nsectors;
  blksize_t geo_sectorsize;
  char geo_model[65];
};
struct block_operations
{
  int (*open)(struct inode *);
  int (*close)(struct inode *);
  ssize_t (*read)(struct inode *, unsigned char *, blkcnt_t, unsigned int);
  ssize_t (*write)(struct inode *, const unsigned char *, blkcnt_t, unsigned int);
  int (*geometry)(struct inode *, struct geometry *);
  int (*ioctl)(struct inode *, int, unsigned long);
#ifndef CONFIG_DISABLE_PSEUDOFS_OPERATIONS
  int (*unlink)(struct inode *);
#endif
};
int register_blockdriver(const char *, const struct block_operations *, mode_t, void *);
int unregister_blockdriver(const char *);
