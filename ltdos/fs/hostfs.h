/****************************************************************************
 * include/ltdos/fs/hostfs.h
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.  The
 * ASF licenses this file to you under the Apache License, Version 2.0 (the
 * "License"); you may not use this file except in compliance with the
 * License.  You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.  See the
 * License for the specific language governing permissions and limitations
 * under the License.
 *
 ****************************************************************************/

#ifndef __INCLUDE_LTDOS_FS_HOSTFS_H
#define __INCLUDE_LTDOS_FS_HOSTFS_H

/****************************************************************************
 * Included Files
 ****************************************************************************/

#ifndef __SIM__
#include "ltdos/sys/types.h"
#include "ltdos/sys/stat.h"
#include "ltdos/sys/statfs.h"
#include "ltdos/dirent.h"
#include "ltdos/time.h"
#else
#include "ltdos-conf.h"
#include "ltdos/stdint.h"
#endif

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

#ifdef __SIM__

/* These must exactly match the definitions from include/dirent.h: */

#define LTDOS_DTYPE_UNKNOWN     0
#define LTDOS_DTYPE_FIFO        1
#define LTDOS_DTYPE_CHR         2
#define LTDOS_DTYPE_SEM         3
#define LTDOS_DTYPE_DIRECTORY   4
#define LTDOS_DTYPE_MQ          5
#define LTDOS_DTYPE_BLK         6
#define LTDOS_DTYPE_SHM         7
#define LTDOS_DTYPE_FILE        8
#define LTDOS_DTYPE_MTD         9
#define LTDOS_DTYPE_LINK        10
#define LTDOS_DTYPE_SOCK        12

/* These must exactly match the definitions from include/sys/stat.h: */

#define LTDOS_S_IFIFO           (1 << 12)
#define LTDOS_S_IFCHR           (2 << 12)
#define LTDOS_S_IFSEM           (3 << 12)
#define LTDOS_S_IFDIR           (4 << 12)
#define LTDOS_S_IFMQ            (5 << 12)
#define LTDOS_S_IFBLK           (6 << 12)
#define LTDOS_S_IFSHM           (7 << 12)
#define LTDOS_S_IFREG           (8 << 12)
#define LTDOS_S_IFMTD           (9 << 12)
#define LTDOS_S_IFLNK           (10 << 12)
#define LTDOS_S_IFSOCK          (12 << 12)
#define LTDOS_S_IFMT            (15 << 12)

/* These must exactly match the definitions from include/fcntl.h: */

#define LTDOS_O_RDONLY          (1 << 0)  /* Open for read access (only) */
#define LTDOS_O_WRONLY          (1 << 1)  /* Open for write access (only) */
#define LTDOS_O_CREAT           (1 << 2)  /* Create file/sem/mq object */
#define LTDOS_O_EXCL            (1 << 3)  /* Name must not exist when opened  */
#define LTDOS_O_APPEND          (1 << 4)  /* Keep contents, append to end */
#define LTDOS_O_TRUNC           (1 << 5)  /* Delete contents */
#define LTDOS_O_NONBLOCK        (1 << 6)  /* Don't wait for data */
#define LTDOS_O_SYNC            (1 << 7)  /* Synchronize output on write */
#define LTDOS_O_TEXT            (1 << 8)  /* Open the file in text (translated) mode. */
#define LTDOS_O_DIRECT          (1 << 9)  /* Avoid caching, write directly to hardware */
#define LTDOS_O_CLOEXEC         (1 << 10) /* Close on execute */
#define LTDOS_O_DIRECTORY       (1 << 11) /* Must be a directory */

#define LTDOS_O_RDWR            (LTDOS_O_RDONLY | LTDOS_O_WRONLY)

/* Should match definition in include/ltdos/fs/fs.h */

#define LTDOS_CH_STAT_MODE      (1 << 0)
#define LTDOS_CH_STAT_UID       (1 << 1)
#define LTDOS_CH_STAT_GID       (1 << 2)
#define LTDOS_CH_STAT_ATIME     (1 << 3)
#define LTDOS_CH_STAT_MTIME     (1 << 4)

#endif /* __SIM__ */

/****************************************************************************
 * Public Type Definitions
 ****************************************************************************/

#ifdef __SIM__

/* These must match the definitions in include/sys/types.h */

typedef int16_t      ltdos_blksize_t;
#  ifdef CONFIG_SMALL_MEMORY
typedef int16_t      ltdos_gid_t;
typedef int16_t      ltdos_uid_t;
typedef uint16_t     ltdos_size_t;
typedef int16_t      ltdos_ssize_t;
#  else /* CONFIG_SMALL_MEMORY */
typedef unsigned int ltdos_gid_t;
typedef unsigned int ltdos_uid_t;
typedef uintptr_t    ltdos_size_t;
typedef intptr_t     ltdos_ssize_t;
#  endif /* CONFIG_SMALL_MEMORY */
typedef uint32_t     ltdos_dev_t;
typedef uint16_t     ltdos_ino_t;
typedef uint16_t     ltdos_nlink_t;
#  ifdef CONFIG_FS_LARGEFILE
typedef int64_t      ltdos_off_t;
typedef uint64_t     ltdos_blkcnt_t;
#  else
typedef int32_t      ltdos_off_t;
typedef uint32_t     ltdos_blkcnt_t;
#  endif
typedef unsigned int ltdos_mode_t;
typedef int          ltdos_fsid_t[2];

/* These must match the definition in include/time.h */

#  ifdef CONFIG_SYSTEM_TIME64
typedef uint64_t     ltdos_time_t;
#  else
typedef uint32_t     ltdos_time_t;
#  endif

struct ltdos_timespec
{
  ltdos_time_t tv_sec;
  long tv_nsec;
};

/* These must exactly match the definition from include/dirent.h: */

struct ltdos_dirent_s
{
  uint8_t      d_type;                      /* type of file */
  char         d_name[CONFIG_NAME_MAX + 1]; /* filename */
};

/* These must exactly match the definition from include/sys/statfs.h: */

struct ltdos_statfs_s
{
  uint32_t       f_type;     /* Type of filesystem */
  ltdos_size_t   f_namelen;  /* Maximum length of filenames */
  ltdos_size_t   f_bsize;    /* Optimal block size for transfers */
  ltdos_blkcnt_t f_blocks;   /* Total data blocks in the file system of this size */
  ltdos_blkcnt_t f_bfree;    /* Free blocks in the file system */
  ltdos_blkcnt_t f_bavail;   /* Free blocks avail to non-superuser */
  ltdos_blkcnt_t f_files;    /* Total file nodes in the file system */
  ltdos_blkcnt_t f_ffree;    /* Free file nodes in the file system */
  ltdos_fsid_t   f_fsid;     /* Encode device type, not yet in use */
};

/* These must exactly match the definition from include/sys/stat.h: */

struct ltdos_stat_s
{
  ltdos_dev_t           st_dev;     /* Device ID of device containing file */
  ltdos_ino_t           st_ino;     /* File serial number */
  ltdos_mode_t          st_mode;    /* File type, attributes, and access mode bits */
  ltdos_nlink_t         st_nlink;   /* Number of hard links to the file */
  ltdos_uid_t           st_uid;     /* User ID of file */
  ltdos_gid_t           st_gid;     /* Group ID of file */
  ltdos_dev_t           st_rdev;    /* Device ID (if file is character or block special) */
  ltdos_off_t           st_size;    /* Size of file/directory, in bytes */
  struct ltdos_timespec st_atim;    /* Time of last access */
  struct ltdos_timespec st_mtim;    /* Time of last modification */
  struct ltdos_timespec st_ctim;    /* Time of last status change */
  ltdos_blksize_t       st_blksize; /* Block size used for filesystem I/O */
  ltdos_blkcnt_t        st_blocks;  /* Number of blocks allocated */
};

#endif /* __SIM__ */

/****************************************************************************
 * Public Function Prototypes
 ****************************************************************************/

#ifdef __SIM__
int           host_open(const char *pathname, int flags, int mode);
int           host_close(int fd);
ltdos_ssize_t host_read(int fd, void *buf, ltdos_size_t count);
ltdos_ssize_t host_write(int fd, const void *buf, ltdos_size_t count);
ltdos_off_t   host_lseek(int fd, ltdos_off_t pos, ltdos_off_t offset,
                         int whence);
int           host_ioctl(int fd, int request, unsigned long arg);
void          host_sync(int fd);
int           host_dup(int fd);
int           host_fstat(int fd, struct ltdos_stat_s *buf);
int           host_fchstat(int fd, const struct ltdos_stat_s *buf,
                           int flags);
int           host_ftruncate(int fd, ltdos_off_t length);
void         *host_opendir(const char *name);
int           host_readdir(void *dirp, struct ltdos_dirent_s *entry);
void          host_rewinddir(void *dirp);
int           host_closedir(void *dirp);
int           host_statfs(const char *path, struct ltdos_statfs_s *buf);
int           host_unlink(const char *pathname);
int           host_mkdir(const char *pathname, int mode);
int           host_rmdir(const char *pathname);
int           host_rename(const char *oldpath, const char *newpath);
int           host_stat(const char *path, struct ltdos_stat_s *buf);
int           host_chstat(const char *path,
                          const struct ltdos_stat_s *buf, int flags);
#else
int           host_open(const char *pathname, int flags, int mode);
int           host_close(int fd);
ssize_t       host_read(int fd, void *buf, size_t count);
ssize_t       host_write(int fd, const void *buf, size_t count);
off_t         host_lseek(int fd, off_t pos, off_t offset, int whence);
int           host_ioctl(int fd, int request, unsigned long arg);
void          host_sync(int fd);
int           host_dup(int fd);
int           host_fstat(int fd, struct stat *buf);
int           host_fchstat(int fd, const struct stat *buf, int flags);
int           host_ftruncate(int fd, off_t length);
void         *host_opendir(const char *name);
int           host_readdir(void *dirp, struct dirent *entry);
void          host_rewinddir(void *dirp);
int           host_closedir(void *dirp);
int           host_statfs(const char *path, struct statfs *buf);
int           host_unlink(const char *pathname);
int           host_mkdir(const char *pathname, int mode);
int           host_rmdir(const char *pathname);
int           host_rename(const char *oldpath, const char *newpath);
int           host_stat(const char *path, struct stat *buf);
int           host_chstat(const char *path,
                          const struct stat *buf, int flags);
#endif /* __SIM__ */

#endif /* __INCLUDE_LTDOS_FS_HOSTFS_H */
