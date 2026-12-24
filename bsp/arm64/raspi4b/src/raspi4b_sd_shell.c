/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_sd_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/crc32.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"
#include "sinxos/sys/mount.h"

#include "raspi4b_sd_shell.h"

static struct inode *g_inode;
static struct geometry g_geometry;
static int g_last_error;
static bool g_opened;
static bool g_writable;

static int parse_u32(const char *text, uint32_t *value)
{
  uint32_t result = 0u;

  if (text == NULL || *text == '\0' || value == NULL)
    {
      return -EINVAL;
    }
  for (const char *p = text; *p != '\0'; p++)
    {
      uint32_t digit;
      if (*p < '0' || *p > '9')
        {
          return -EINVAL;
        }
      digit = (uint32_t)(*p - '0');
      if (result > (UINT32_MAX - digit) / 10u)
        {
          return -ERANGE;
        }
      result = result * 10u + digit;
    }
  *value = result;
  return 0;
}

static int reply(const struct sinxos_shell_io_s *io, const char *action,
                 int ret)
{
  char text[128];
  const char *label = action != NULL && strlen(action) <= 24u ? action :
                      "invalid";
  int length = snprintf(text, sizeof(text), "SD %s error=%d\n",
                        label, ret);

  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  char text[224];
  int length;

  if (g_opened)
    {
      if (g_inode->u.i_bops->geometry(g_inode, &g_geometry) < 0)
        {
          g_last_error = -EIO;
          return reply(io, "status", -EIO);
        }
    }
  length = snprintf(text, sizeof(text),
                    "SD open=%u write=%u sectors=%llu size=%lu "
                    "available=%u last_error=%d error=0\n",
                    g_opened ? 1u : 0u,
                    g_writable ? 1u : 0u,
                    (unsigned long long)g_geometry.geo_nsectors,
                    (unsigned long)g_geometry.geo_sectorsize,
                    g_geometry.geo_available != 0u ? 1u : 0u,
                    g_last_error);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      return 0;
    }
  return -EOVERFLOW;
}

static int open_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  int flags = MS_RDONLY;
  int ret;

  if (argc != 3)
    {
      return reply(io, "usage", -EINVAL);
    }
  if (g_opened)
    {
      return reply(io, "open", -EBUSY);
    }
  if (strcmp(argv[2], "ro") == 0)
    {
      flags = MS_RDONLY;
    }
  else if (strcmp(argv[2], "rw") == 0)
    {
#ifndef CONFIG_RASPI4B_SD_WRITE
      return reply(io, "open", -EACCES);
#else
      flags = 0;
#endif
    }
  else
    {
      return reply(io, "open", -EINVAL);
    }

  ret = open_blockdriver("/dev/mmcsd0", flags, &g_inode);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "open", ret);
    }
  ret = g_inode->u.i_bops->geometry(g_inode, &g_geometry);
  if (ret < 0 || !g_geometry.geo_available ||
      g_geometry.geo_sectorsize != 512 ||
      g_geometry.geo_nsectors == 0)
    {
      g_last_error = ret < 0 ? ret : -EIO;
      (void)close_blockdriver(g_inode);
      g_inode = NULL;
      return reply(io, "open", g_last_error);
    }
  g_opened = true;
  g_writable = flags == 0;
  g_last_error = 0;
  return reply(io, "open", 0);
}

static int read_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint8_t buffer[512];
  uint32_t sector;
  ssize_t transferred;
  char text[160];
  int ret;
  int length;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "read", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &sector);
  if (ret < 0 || (uint64_t)sector >= g_geometry.geo_nsectors)
    {
      return reply(io, "read", ret < 0 ? ret : -EINVAL);
    }
  transferred = g_inode->u.i_bops->read(g_inode, buffer, sector, 1u);
  if (transferred != 1)
    {
      g_last_error = transferred < 0 ? (int)transferred : -EIO;
      return reply(io, "read", g_last_error);
    }
  length = snprintf(text, sizeof(text),
                    "SD read sector=%lu crc=%08lx bytes=%lu error=0\n",
                    (unsigned long)sector,
                    (unsigned long)(crc32part(buffer, sizeof(buffer),
                                              0xffffffffu) ^ 0xffffffffu),
                    (unsigned long)sizeof(buffer));
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      g_last_error = 0;
      return 0;
    }
  return -EOVERFLOW;
}

static int write_command(const struct sinxos_shell_io_s *io, int argc,
                         char *argv[])
{
#ifdef CONFIG_RASPI4B_SD_WRITE
  uint8_t buffer[512];
  uint32_t sector;
  uint32_t value;
  ssize_t transferred;
  int ret;
#endif

  if (argc != 4 || !g_opened)
    {
      return reply(io, "write", !g_opened ? -EBUSY : -EINVAL);
    }
#ifndef CONFIG_RASPI4B_SD_WRITE
  (void)argv;
  return reply(io, "write", -EACCES);
#else
  if (!g_writable || g_inode->u.i_bops->write == NULL)
    {
      return reply(io, "write", -EROFS);
    }
  ret = parse_u32(argv[2], &sector);
  if (ret == 0)
    {
      ret = parse_u32(argv[3], &value);
    }
  if (ret < 0 || value > 0xffu ||
      (uint64_t)sector >= g_geometry.geo_nsectors)
    {
      return reply(io, "write", ret < 0 ? ret : -EINVAL);
    }
  memset(buffer, (int)value, sizeof(buffer));
  transferred = g_inode->u.i_bops->write(g_inode, buffer, sector, 1u);
  if (transferred != 1)
    {
      g_last_error = transferred < 0 ? (int)transferred : -EIO;
      return reply(io, "write", g_last_error);
    }
  g_last_error = 0;
  return reply(io, "write", 0);
#endif
}

static int close_session(void)
{
  int ret;

  if (g_inode != NULL)
    {
      ret = close_blockdriver(g_inode);
      g_inode = NULL;
      g_opened = false;
      g_writable = false;
      memset(&g_geometry, 0, sizeof(g_geometry));
      g_last_error = ret < 0 ? ret : 0;
      return ret;
    }
  return 0;
}

static int close_command(const struct sinxos_shell_io_s *io)
{
  if (!g_opened)
    {
      return reply(io, "close", -ENODEV);
    }
  return reply(io, "close", close_session());
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  if (io == NULL || io->write == NULL || argv == NULL || argc < 2)
    {
      return -EINVAL;
    }
  if (argc == 2 && strcmp(argv[1], "status") == 0)
    {
      return status_command(io);
    }
  if (strcmp(argv[1], "open") == 0)
    {
      return open_command(io, argc, argv);
    }
  if (strcmp(argv[1], "read") == 0)
    {
      return read_command(io, argc, argv);
    }
  if (strcmp(argv[1], "write") == 0)
    {
      return write_command(io, argc, argv);
    }
  if (argc == 2 && strcmp(argv[1], "close") == 0)
    {
      return close_command(io);
    }
  return reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_sd_command =
{
  "sd",
  "Control an explicit Raspberry Pi 4B /dev/mmcsd0 block session",
  "sd status|open ro|rw|read sector|write sector byte|close",
  "open selects the already-registered /dev/mmcsd0 block driver. ro is "
  "always available; rw requires the configured SD write path and still "
  "obeys the FAT data-partition boundary. read returns one 512-byte sector "
  "CRC32; write fills one sector only after range validation. No sector is "
  "accessed until read/write is requested and no data is replayed. This "
  "command does not claim lower-driver recovery; use the dedicated SD "
  "diagnostic/reboot path after a hardware failure.",
  command
};
