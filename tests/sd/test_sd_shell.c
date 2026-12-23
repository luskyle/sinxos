/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/fs/fs.h"
#include "sinxos/sys/mount.h"
#include "sinxos/libs/shell.h"
#include "raspi4b_sd_shell.h"

static struct block_operations g_bops;
static struct inode g_inode;
static struct geometry g_geo;
static unsigned int g_opens;
static unsigned int g_closes;
static unsigned int g_reads;
static unsigned int g_writes;
static int g_read_result;
static int g_write_result;
static char g_output[1024];
static size_t g_output_length;

uint32_t crc32part(const uint8_t *data, size_t size, uint32_t crc)
{
  (void)data;
  (void)size;
  return crc ^ 0x12345678u;
}

int open_blockdriver(const char *path, int flags, struct inode **inode)
{
  assert(strcmp(path, "/dev/mmcsd0") == 0);
  g_opens++;
  *inode = &g_inode;
  if ((flags & MS_RDONLY) == 0)
    {
      assert(g_writes != 99u);
    }
  return 0;
}

int close_blockdriver(struct inode *inode)
{
  assert(inode == &g_inode);
  g_closes++;
  return 0;
}

static void output(void *context, const char *data, size_t length)
{
  assert(context == g_output);
  assert(g_output_length + length < sizeof(g_output));
  memcpy(g_output + g_output_length, data, length);
  g_output_length += length;
  g_output[g_output_length] = '\0';
}

static long read_block(struct inode *inode, unsigned char *buffer,
                       uint32_t sector, unsigned int count)
{
  assert(inode == &g_inode && count == 1u && sector < g_geo.geo_nsectors);
  g_reads++;
  if (g_read_result < 0)
    {
      return g_read_result;
    }
  memset(buffer, 0x33, 512u);
  return 1;
}

static long write_block(struct inode *inode, const unsigned char *buffer,
                        uint32_t sector, unsigned int count)
{
  assert(inode == &g_inode && count == 1u && sector < g_geo.geo_nsectors);
  (void)buffer;
  g_writes++;
  return g_write_result < 0 ? g_write_result : 1;
}

static int geometry(struct inode *inode, struct geometry *geo)
{
  assert(inode == &g_inode);
  *geo = g_geo;
  return 0;
}

static int run(const char *line)
{
  char copy[128];
  char *argv[8];
  int argc = 0;
  char *cursor;
  struct sinxos_shell_io_s io = {0};

  strncpy(copy, line, sizeof(copy) - 1u);
  copy[sizeof(copy) - 1u] = '\0';
  cursor = copy;
  while (*cursor != '\0' && argc < 8)
    {
      while (*cursor == ' ')
        {
          cursor++;
        }
      if (*cursor == '\0')
        {
          break;
        }
      argv[argc++] = cursor;
      while (*cursor != '\0' && *cursor != ' ')
        {
          cursor++;
        }
      if (*cursor == ' ')
        {
          *cursor++ = '\0';
        }
    }
  io.arg = g_output;
  io.write = output;
  g_output_length = 0u;
  g_output[0] = '\0';
  return g_raspi4b_sd_command.handler(&io, argc, argv);
}

int main(void)
{
  memset(&g_bops, 0, sizeof(g_bops));
  g_bops.read = read_block;
  g_bops.write = write_block;
  g_bops.geometry = geometry;
  g_inode.i_bops = &g_bops;
  g_inode.u.i_bops = &g_bops;
  g_geo.geo_available = true;
  g_geo.geo_sectorsize = 512;
  g_geo.geo_nsectors = 4;
  assert(strcmp(g_raspi4b_sd_command.name, "sd") == 0);
  assert(run("sd read 0") == -EBUSY);
  assert(run("sd open ro") == 0 && g_opens == 1u);
  assert(run("sd status") == 0 &&
         strstr(g_output, "open=1 write=0 sectors=4") != NULL);
  assert(run("sd read 0") == 0 && g_reads == 1u &&
         strstr(g_output, "crc=12345678") != NULL);
  assert(run("sd read 4") == -EINVAL && g_reads == 1u);
#ifdef CONFIG_RASPI4B_SD_WRITE
  assert(run("sd write 0 0") == -EROFS && g_writes == 0u);
#else
  assert(run("sd write 0 0") == -EACCES && g_writes == 0u);
#endif
  assert(run("sd close") == 0 && g_closes == 1u);
  assert(run("sd close") == -ENODEV);
  g_read_result = -EIO;
  assert(run("sd open ro") == 0);
  assert(run("sd read 1") == -EIO && g_reads == 2u);
  assert(run("sd close") == 0);
#ifdef CONFIG_RASPI4B_SD_WRITE
  assert(run("sd open rw") == 0);
  assert(run("sd write 1 42") == 0 && g_writes == 1u);
  assert(run("sd close") == 0);
#endif
  puts("Pi 4B SD shell tests passed.");
  return 0;
}
