/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_sd.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "raspi4b_emmc2.h"
#include "raspi4b_sd.h"

#define SD_BASE              (CONFIG_DEVICEIO_BASEADDR + 0x340000)
#define SD_BLOCK             0x04
#define SD_ARG               0x08
#define SD_COMMAND           0x0c
#define SD_RESPONSE          0x10
#define SD_DATA              0x20
#define SD_PRESENT           0x24
#define SD_CONTROL0          0x28
#define SD_CONTROL1          0x2c
#define SD_STATUS            0x30
#define SD_STATUS_ENABLE     0x34
#define SD_SIGNAL_ENABLE     0x38
#define SD_VERSION           0xfc

#define SD_INT_COMMAND       (1u << 0)
#define SD_INT_TRANSFER      (1u << 1)
#define SD_INT_WRITE_READY   (1u << 4)
#define SD_INT_READ_READY    (1u << 5)
#define SD_INT_ERROR         (1u << 15)
#define SD_INT_CMD_TIMEOUT   (1u << 16)
#define SD_INT_DATA_TIMEOUT  (1u << 20)
#define SD_R1_ERRORS         0xfdffe008u
#define SD_BLOCK_SIZE        512u
#define SD_POLL_US           10u
#define SD_TIMEOUT_US        1000000u

#define SD_RESP_NONE         0x00u
#define SD_RESP_LONG         0x09u
#define SD_RESP_SHORT        0x1au
#define SD_RESP_BUSY         0x1bu
#define SD_RESP_OCR          0x02u
#define SD_CMD_DATA          0x20u
#define SD_TRANSFER_READ     0x10u
#define SD_WRITE_ENABLED     (1u << 19)

struct raspi4b_sd_state_s
{
  uint64_t sectors;
#ifdef CONFIG_RASPI4B_SD_FAT
  uint64_t write_start;
  uint64_t write_end;
#endif
  uint32_t rca;
  bool high_capacity;
  bool card_writable;
  bool ready;
  bool registered;
};

static struct raspi4b_sd_state_s g_sd;
static mutex_t g_sd_lock = NXMUTEX_INITIALIZER;
static const char *g_sd_stage = "not-started";

static uint32_t sd_read_reg(unsigned int offset)
{
  return *(volatile uint32_t *)(uintptr_t)(SD_BASE + offset);
}

static void sd_write_reg(unsigned int offset, uint32_t value)
{
  *(volatile uint32_t *)(uintptr_t)(SD_BASE + offset) = value;

  /* BCM2711 requires separation between writes at identification clock. */

  up_udelay(20);
}

static int sd_wait_reg(unsigned int offset, uint32_t mask, uint32_t expected)
{
  unsigned int elapsed;

  for (elapsed = 0; elapsed < SD_TIMEOUT_US; elapsed += SD_POLL_US)
    {
      if ((sd_read_reg(offset) & mask) == expected)
        {
          return 0;
        }

      up_udelay(SD_POLL_US);
    }

  return -ETIMEDOUT;
}

static int sd_wait_interrupt(uint32_t wanted)
{
  unsigned int elapsed;

  for (elapsed = 0; elapsed < SD_TIMEOUT_US; elapsed += SD_POLL_US)
    {
      uint32_t status = sd_read_reg(SD_STATUS);

      if ((status & (SD_INT_ERROR | 0xffff0000u)) != 0)
        {
          return (status & (SD_INT_CMD_TIMEOUT | SD_INT_DATA_TIMEOUT)) != 0 ?
                 -ETIMEDOUT : -EIO;
        }

      if ((status & wanted) != 0)
        {
          sd_write_reg(SD_STATUS, wanted);
          return 0;
        }

      up_udelay(SD_POLL_US);
    }

  return -ETIMEDOUT;
}

static int sd_command(unsigned int command, uint32_t argument,
                      uint32_t flags, uint32_t transfer, uint32_t *response)
{
  int ret;
  unsigned int i;

  ret = sd_wait_reg(SD_PRESENT, 3, 0);
  if (ret < 0)
    {
      return ret;
    }

  sd_write_reg(SD_STATUS, 0xffffffffu);
  sd_write_reg(SD_ARG, argument);
  sd_write_reg(SD_COMMAND, ((command << 8 | flags) << 16) | transfer);
  ret = sd_wait_interrupt(SD_INT_COMMAND);
  if (ret < 0)
    {
      return ret;
    }

  if (response != NULL)
    {
      for (i = 0; i < 4; i++)
        {
          response[i] = sd_read_reg(SD_RESPONSE + i * 4);
        }
    }

  if ((flags & 3u) == 3u)
    {
      return sd_wait_interrupt(SD_INT_TRANSFER);
    }

  return 0;
}

static int sd_r1(unsigned int command, uint32_t argument, uint32_t flags,
                 uint32_t transfer, uint32_t *response)
{
  uint32_t result[4];
  int ret = sd_command(command, argument, flags, transfer, result);

  if (ret < 0)
    {
      return ret;
    }

  if ((result[0] & SD_R1_ERRORS) != 0)
    {
      return -EIO;
    }

  if (response != NULL)
    {
      *response = result[0];
    }

  return 0;
}

/* R2 response registers contain CSD bits 127:8, without the CRC byte. */

static uint32_t sd_csd_bits(const uint32_t *response, unsigned int lsb,
                            unsigned int count)
{
  uint32_t value = 0;
  unsigned int i;

  for (i = 0; i < count; i++)
    {
      unsigned int bit = lsb + i - 8;
      value |= ((response[bit / 32] >> (bit % 32)) & 1u) << i;
    }

  return value;
}

static int sd_host_initialize(uint32_t capabilities)
{
  uint32_t base_hz = ((capabilities >> 8) & 0xffu) * 1000000u;
  uint32_t divisor;
  uint32_t encoded;
  uint32_t clock;
  int ret;

  if ((capabilities & (1u << 24)) == 0 || base_hz < 400000 ||
      ((sd_read_reg(SD_VERSION) >> 16) & 0xffu) < 2)
    {
      return -ENOTSUP;
    }

  divisor = (base_hz + 399999u) / 400000u;
  divisor = (divisor + 1u) & ~1u;
  if (divisor > 2046u || base_hz / divisor < 200000u)
    {
      return -ENOTSUP;
    }

  sd_write_reg(SD_CONTROL1, 1u << 24);
  ret = sd_wait_reg(SD_CONTROL1, 1u << 24, 0);
  if (ret < 0)
    {
      return ret;
    }

  sd_write_reg(SD_SIGNAL_ENABLE, 0);
  sd_write_reg(SD_STATUS_ENABLE, 0x07ff0033u);
  sd_write_reg(SD_STATUS, 0xffffffffu);
  sd_write_reg(SD_CONTROL0, 0x00000f00u);
  up_udelay(10000);

  encoded = divisor / 2;
  clock = ((encoded & 0xffu) << 8) | ((encoded & 0x300u) >> 2);
  clock |= 1u | (0x0eu << 16);
  sd_write_reg(SD_CONTROL1, clock);
  ret = sd_wait_reg(SD_CONTROL1, 2u, 2u);
  if (ret < 0)
    {
      return ret;
    }

  sd_write_reg(SD_CONTROL1, clock | 4u);
  up_udelay(1000);
  return 0;
}

static int sd_card_initialize(void)
{
  uint32_t response[4];
  uint32_t status;
  uint32_t csd_type;
  uint32_t size;
  uint32_t block_bits;
  uint32_t multiplier;
  uint64_t sectors;
  unsigned int attempt;
  int ret;

  g_sd_stage = "cmd0";
  ret = sd_command(0, 0, SD_RESP_NONE, 0, NULL);
  if (ret < 0)
    {
      return ret;
    }

  up_udelay(2000);
  g_sd_stage = "cmd8";
  ret = sd_command(8, 0x1aau, SD_RESP_SHORT, 0, response);
  if (ret < 0)
    {
      return ret;
    }

  if ((response[0] & 0xfffu) != 0x1aau)
    {
      return -ENOTSUP;
    }

  g_sd_stage = "acmd41";
  for (attempt = 0; attempt < 100; attempt++)
    {
      ret = sd_r1(55, 0, SD_RESP_SHORT, 0, &status);
      if (ret < 0 || (status & (1u << 5)) == 0)
        {
          return ret < 0 ? ret : -EIO;
        }

      ret = sd_command(41, 0x40ff8000u, SD_RESP_OCR, 0, response);
      if (ret < 0)
        {
          return ret;
        }

      if ((response[0] & (1u << 31)) != 0)
        {
          break;
        }

      up_udelay(10000);
    }

  if (attempt == 100)
    {
      return -ETIMEDOUT;
    }

  g_sd.high_capacity = (response[0] & (1u << 30)) != 0;
  g_sd_stage = "cmd2";
  ret = sd_command(2, 0, SD_RESP_LONG, 0, response);
  if (ret < 0)
    {
      return ret;
    }

  g_sd_stage = "cmd3";
  ret = sd_command(3, 0, SD_RESP_SHORT, 0, response);
  if (ret < 0)
    {
      return ret;
    }

  if ((response[0] & 0xe000u) != 0 || (response[0] & 0xffff0000u) == 0)
    {
      return -EIO;
    }

  g_sd.rca = response[0] & 0xffff0000u;
  g_sd_stage = "cmd9";
  ret = sd_command(9, g_sd.rca, SD_RESP_LONG, 0, response);
  if (ret < 0)
    {
      return ret;
    }

  g_sd.card_writable = sd_csd_bits(response, 12, 2) == 0;
  csd_type = sd_csd_bits(response, 126, 2);
  if (csd_type == 1 && g_sd.high_capacity)
    {
      sectors = ((uint64_t)sd_csd_bits(response, 48, 22) + 1) * 1024;
    }
  else if (csd_type == 0 && !g_sd.high_capacity)
    {
      size = sd_csd_bits(response, 62, 12);
      multiplier = sd_csd_bits(response, 47, 3);
      block_bits = sd_csd_bits(response, 80, 4);
      if (block_bits < 9 || block_bits > 11)
        {
          return -ENOTSUP;
        }

      sectors = ((uint64_t)size + 1) << (multiplier + block_bits - 7);
      if (sectors > (1ull << 23))
        {
          return -ENOTSUP;
        }
    }
  else
    {
      return -ENOTSUP;
    }

  if (sectors == 0 || sectors > (uint64_t)(blkcnt_t)-1)
    {
      return -EOVERFLOW;
    }

  g_sd_stage = "cmd7";
  ret = sd_r1(7, g_sd.rca, SD_RESP_BUSY, 0, NULL);
  if (ret < 0)
    {
      return ret;
    }

  if (!g_sd.high_capacity)
    {
      g_sd_stage = "cmd16";
      ret = sd_r1(16, SD_BLOCK_SIZE, SD_RESP_SHORT, 0, NULL);
      if (ret < 0)
        {
          return ret;
        }
    }

  g_sd.sectors = sectors;
  return 0;
}

static int sd_read_sector(uint32_t sector, unsigned char *buffer)
{
  uint32_t argument = g_sd.high_capacity ? sector : sector * SD_BLOCK_SIZE;
  unsigned int i;
  int ret;

  sd_write_reg(SD_BLOCK, (1u << 16) | SD_BLOCK_SIZE);
  ret = sd_r1(17, argument, SD_RESP_SHORT | SD_CMD_DATA,
              SD_TRANSFER_READ, NULL);
  if (ret < 0)
    {
      return ret;
    }

  ret = sd_wait_interrupt(SD_INT_READ_READY);
  if (ret < 0)
    {
      return ret;
    }

  for (i = 0; i < SD_BLOCK_SIZE; i += 4)
    {
      uint32_t word = sd_read_reg(SD_DATA);
      buffer[i] = word;
      buffer[i + 1] = word >> 8;
      buffer[i + 2] = word >> 16;
      buffer[i + 3] = word >> 24;
    }

  return sd_wait_interrupt(SD_INT_TRANSFER);
}

static int sd_check_range(blkcnt_t start, unsigned int count)
{
  if (!g_sd.ready)
    {
      return -ENODEV;
    }

  if ((uint64_t)start > g_sd.sectors ||
      (uint64_t)count > g_sd.sectors - (uint64_t)start)
    {
      return -EINVAL;
    }

  return 0;
}

#ifdef CONFIG_RASPI4B_SD_WRITE
static int sd_write_sector(uint32_t sector, const unsigned char *buffer)
{
  uint32_t argument = g_sd.high_capacity ? sector : sector * SD_BLOCK_SIZE;
  uint32_t status;
  unsigned int i;
  int ret;

  sd_write_reg(SD_BLOCK, (1u << 16) | SD_BLOCK_SIZE);
  ret = sd_r1(24, argument, SD_RESP_SHORT | SD_CMD_DATA, 0, NULL);
  if (ret < 0)
    {
      return ret;
    }

  ret = sd_wait_interrupt(SD_INT_WRITE_READY);
  if (ret < 0)
    {
      return ret;
    }

  for (i = 0; i < SD_BLOCK_SIZE; i += 4)
    {
      uint32_t word = (uint32_t)buffer[i] |
                      (uint32_t)buffer[i + 1] << 8 |
                      (uint32_t)buffer[i + 2] << 16 |
                      (uint32_t)buffer[i + 3] << 24;
      *(volatile uint32_t *)(uintptr_t)(SD_BASE + SD_DATA) = word;
    }

  ret = sd_wait_interrupt(SD_INT_TRANSFER);
  if (ret < 0)
    {
      return ret;
    }

  for (i = 0; i < 100; i++)
    {
      ret = sd_r1(13, g_sd.rca, SD_RESP_SHORT, 0, &status);
      if (ret < 0)
        {
          return ret;
        }

      if ((status & (1u << 8)) != 0 && ((status >> 9) & 15u) == 4u)
        {
          return 0;
        }

      up_udelay(10000);
    }

  return -ETIMEDOUT;
}

static ssize_t sd_block_write(struct inode *inode, const unsigned char *buffer,
                              blkcnt_t start, unsigned int count)
{
  unsigned int i;
  int ret;

  (void)inode;
  if (buffer == NULL)
    {
      return -EINVAL;
    }

  ret = nxmutex_lock(&g_sd_lock);
  if (ret < 0)
    {
      return ret;
    }

  ret = sd_check_range(start, count);
#ifdef CONFIG_RASPI4B_SD_FAT
  if (ret == 0 && count != 0 &&
      ((uint64_t)start < g_sd.write_start ||
       (uint64_t)start >= g_sd.write_end ||
       (uint64_t)count > g_sd.write_end - (uint64_t)start))
    {
      ret = -EACCES;
    }
#endif
  if (ret == 0 && (!g_sd.card_writable ||
                   (sd_read_reg(SD_PRESENT) & SD_WRITE_ENABLED) == 0))
    {
      ret = -EROFS;
    }

  if (ret == 0)
    {
      ret = 0;
      for (i = 0; i < count; i++)
        {
          ret = sd_write_sector((uint32_t)((uint64_t)start + i),
                                buffer + (size_t)i * SD_BLOCK_SIZE);
          if (ret < 0)
            {
              g_sd.ready = false;
              break;
            }
        }
    }

  nxmutex_unlock(&g_sd_lock);
  return ret < 0 ? ret : (ssize_t)count;
}
#endif

static ssize_t sd_block_read(struct inode *inode, unsigned char *buffer,
                             blkcnt_t start, unsigned int count)
{
  unsigned int i;
  int ret;

  (void)inode;
  if (buffer == NULL)
    {
      return -EINVAL;
    }

  ret = nxmutex_lock(&g_sd_lock);
  if (ret < 0)
    {
      return ret;
    }

  ret = sd_check_range(start, count);
  if (ret == 0)
    {
      ret = 0;
      for (i = 0; i < count; i++)
        {
          ret = sd_read_sector((uint32_t)((uint64_t)start + i),
                               buffer + (size_t)i * SD_BLOCK_SIZE);
          if (ret < 0)
            {
              g_sd.ready = false;
              break;
            }
        }
    }

  nxmutex_unlock(&g_sd_lock);
  return ret < 0 ? ret : (ssize_t)count;
}

static int sd_block_geometry(struct inode *inode, struct geometry *geometry)
{
  int ret;

  (void)inode;
  if (geometry == NULL)
    {
      return -EINVAL;
    }

  ret = nxmutex_lock(&g_sd_lock);
  if (ret < 0)
    {
      return ret;
    }

  memset(geometry, 0, sizeof(*geometry));
  geometry->geo_available = g_sd.ready;
#ifdef CONFIG_RASPI4B_SD_WRITE
  geometry->geo_writeenabled = g_sd.ready && g_sd.card_writable &&
                               (sd_read_reg(SD_PRESENT) & SD_WRITE_ENABLED) != 0;
#endif
  geometry->geo_nsectors = (blkcnt_t)g_sd.sectors;
  geometry->geo_sectorsize = SD_BLOCK_SIZE;
  nxmutex_unlock(&g_sd_lock);
  return 0;
}

static const struct block_operations g_sd_bops =
{
  .read = sd_block_read,
#ifdef CONFIG_RASPI4B_SD_WRITE
  .write = sd_block_write,
#endif
  .geometry = sd_block_geometry,
};

int raspi4b_sd_register(void)
{
  struct raspi4b_emmc2_info_s info;
  int ret = nxmutex_lock(&g_sd_lock);

  if (ret < 0)
    {
      return ret;
    }

  if (g_sd.registered)
    {
      ret = -EALREADY;
      goto out;
    }

  g_sd_stage = "probe";
  ret = raspi4b_emmc2_probe(&info);
  if (ret < 0)
    {
      goto out;
    }

  g_sd_stage = "host";
  ret = sd_host_initialize(info.capabilities);
  if (ret < 0)
    {
      goto out;
    }

  ret = sd_card_initialize();
  if (ret < 0)
    {
      goto out;
    }

  g_sd_stage = "register";
  g_sd.ready = true;
  ret = register_blockdriver("/dev/mmcsd0", &g_sd_bops,
#ifdef CONFIG_RASPI4B_SD_WRITE
                             0660,
#else
                             0444,
#endif
                             &g_sd);
  if (ret < 0)
    {
      g_sd.ready = false;
      goto out;
    }

  g_sd.registered = true;
  g_sd_stage = "ready";

out:
  nxmutex_unlock(&g_sd_lock);
  return ret;
}

#ifdef CONFIG_RASPI4B_SD_FAT
static uint32_t sd_le32(const unsigned char *p)
{
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
         (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int raspi4b_sd_register_data_partition(void)
{
  unsigned char sector[SD_BLOCK_SIZE];
  uint64_t start[4];
  uint64_t size[4];
  unsigned int i;
  unsigned int j;
  int ret;

  ret = nxmutex_lock(&g_sd_lock);
  if (ret < 0)
    {
      return ret;
    }

  g_sd_stage = "partition-table";
  ret = sd_check_range(0, 1);
  if (ret < 0)
    {
      goto out;
    }

  ret = sd_read_sector(0, sector);
  if (ret < 0)
    {
      g_sd.ready = false;
      goto out;
    }

  ret = -EINVAL;
  if (sector[510] != 0x55 || sector[511] != 0xaa)
    {
      goto out;
    }

  for (i = 0; i < 4; i++)
    {
      const unsigned char *entry = sector + 446 + i * 16;
      unsigned int type = entry[4];

      start[i] = sd_le32(entry + 8);
      size[i] = sd_le32(entry + 12);
      if (type == 0)
        {
          if (start[i] != 0 || size[i] != 0 || i < 2)
            {
              goto out;
            }

          continue;
        }

      if (type == 0x05 || type == 0x0f || type == 0x85 || type == 0xee ||
          start[i] == 0 || size[i] == 0 || start[i] >= g_sd.sectors ||
          size[i] > g_sd.sectors - start[i] ||
          (i < 2 && type != 0x0b && type != 0x0c))
        {
          goto out;
        }
    }

  if (start[0] + size[0] > start[1] ||
      start[1] > INT32_MAX || size[1] > INT32_MAX)
    {
      goto out;
    }

  for (i = 0; i < 4; i++)
    {
      for (j = i + 1; j < 4; j++)
        {
          if (size[i] != 0 && size[j] != 0 &&
              start[i] < start[j] + size[j] &&
              start[j] < start[i] + size[i])
            {
              goto out;
            }
        }
    }

  g_sd_stage = "data-volume";
  ret = sd_read_sector((uint32_t)start[1], sector);
  if (ret < 0)
    {
      g_sd.ready = false;
      goto out;
    }

  if (sector[510] != 0x55 || sector[511] != 0xaa ||
      sector[11] != 0 || sector[12] != 2 ||
      sd_le32(sector + 28) != start[1] ||
      memcmp(sector + 71, "SINXOSDATA ", 11) != 0 ||
      memcmp(sector + 82, "FAT32   ", 8) != 0)
    {
      ret = -EINVAL;
      goto out;
    }

  nxmutex_unlock(&g_sd_lock);
  ret = register_blockpartition("/dev/mmcsd0p2", 0660, "/dev/mmcsd0",
                                (off_t)start[1], (off_t)size[1]);
  if (ret < 0)
    {
      return ret;
    }

  ret = nxmutex_lock(&g_sd_lock);
  if (ret < 0)
    {
      return ret;
    }

  g_sd.write_start = start[1];
  g_sd.write_end = start[1] + size[1];
  g_sd_stage = "data-ready";
  ret = 0;
out:
  nxmutex_unlock(&g_sd_lock);
  return ret;
}

#ifdef CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP
int raspi4b_sd_partition_selftest(void)
{
  unsigned char buffer[SD_BLOCK_SIZE * 2] = { 0 };
  struct inode *partition;
  blkcnt_t count = (blkcnt_t)(g_sd.write_end - g_sd.write_start);
  int end_error = g_sd.write_end == g_sd.sectors ? -EINVAL : -EACCES;
  int ret;
  int close_ret;

  ret = open_blockdriver("/dev/mmcsd0p2", 0, &partition);
  if (ret < 0)
    {
      return ret;
    }

  ret = 0;
  if (sd_block_write(NULL, buffer, 0, 1) != -EACCES ||
      sd_block_write(NULL, buffer, g_sd.write_start - 1, 2) != -EACCES ||
      sd_block_write(NULL, buffer, g_sd.write_end - 1, 2) != end_error ||
      sd_block_write(NULL, buffer, g_sd.write_end, 1) != end_error ||
      partition->u.i_bops->write(partition, buffer, count, 1) != -EINVAL ||
      partition->u.i_bops->write(partition, buffer, count - 1, 2) != -EINVAL ||
      partition->u.i_bops->write(partition, buffer, (blkcnt_t)-1, 2) != -EINVAL ||
      partition->u.i_bops->read(partition, buffer, (blkcnt_t)-1, 2) != -EINVAL)
    {
      ret = -EIO;
    }

  close_ret = close_blockdriver(partition);
  return ret < 0 ? ret : close_ret;
}
#endif
#endif

const char *raspi4b_sd_stage(void)
{
  return g_sd_stage;
}
