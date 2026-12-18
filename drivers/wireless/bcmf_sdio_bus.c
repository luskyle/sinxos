/****************************************************************************
 * drivers/wireless/bcmf_sdio_bus.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independent implementation. Backplane register definitions and CR4
 * preparation are checked against Apache NuttX nuttx-12.9.0 bcm43xxx
 * bcmf_core.c, bcmf_chip_43455.c and bcmf_sdio_regs.h. TCM bank geometry
 * definitions are checked against Linux v6.12 brcmfmac chip.c.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcmf_sdio_bus.h"

#define BCMF_WINDOW_REGISTER 0x1000au
#define BCMF_WINDOW_SIZE     0x8000u
#define BCMF_WINDOW_MASK     0xffff8000u
#define BCMF_ACCESS_32       0x8000u
#define BCMF_BYTE_LIMIT      512u
#define BCMF_BYTE_FALLBACK   256u
#define BCMF_CHIPCOMMON      0x18000000u
#define BCMF_CR4             0x18002000u
#define BCMF_CR4_WRAPPER     0x18102000u
#define BCMF_IOCTL          (BCMF_CR4_WRAPPER + 0x408u)
#define BCMF_RESET          (BCMF_CR4_WRAPPER + 0x800u)
#define BCMF_CLK             1u
#define BCMF_FGC             2u
#define BCMF_HALT            0x20u
#define BCMF_CR4_CAP        (BCMF_CR4 + 0x04u)
#define BCMF_CR4_BANKIDX    (BCMF_CR4 + 0x40u)
#define BCMF_CR4_BANKINFO   (BCMF_CR4 + 0x44u)
#define BCMF_RAM_BASE        0x198000u
#define BCMF_RAM_SIZE       (800u * 1024u)

static int bcmf_byte(struct bcmf_sdio_bus_s *bus, bool write,
                      uint32_t address, uint8_t *value)
{
  uint8_t flags = 0;
  int ret;

  if (write)
    {
      ret = sdhci_sdio_write_byte(bus->host, 1, address, *value, &flags);
    }
  else
    {
      ret = sdhci_sdio_read_byte(bus->host, 1, address, value, &flags);
    }

  bus->last_flags = flags;
  if (ret < 0 || flags != 0)
    {
      bus->window_valid = false;
      return ret < 0 ? ret : -EIO;
    }

  return 0;
}

int bcmf_sdio_bus_begin(struct bcmf_sdio_bus_s *bus,
                        struct sdhci_sdio_host_s *host)
{
  uint8_t fbr[2];
  unsigned int i;
  int ret;

  if (bus == NULL || host == NULL || host->ops.read == NULL ||
      host->ops.write == NULL || host->ops.delay_us == NULL)
    {
      return -EINVAL;
    }

  if (bus->active)
    {
      return -EBUSY;
    }

  memset(bus, 0, sizeof(*bus));
  bus->host = host;
  for (i = 0; i < 2; i++)
    {
      uint8_t flags = 0;

      ret = sdhci_sdio_read_byte(host, 0, 0x110u + i, &fbr[i], &flags);
      if (ret < 0 || flags != 0)
        {
          return ret < 0 ? ret : -EIO;
        }
    }

  bus->block_size = (unsigned int)fbr[0] | ((unsigned int)fbr[1] << 8);
  if (bus->block_size > BCMF_BYTE_LIMIT)
    {
      return -ENOTSUP;
    }

  for (i = 0; i < 3; i++)
    {
      ret = bcmf_byte(bus, false, BCMF_WINDOW_REGISTER + i,
                       &bus->saved_window[i]);
      if (ret < 0)
        {
          return ret;
        }
    }

  bus->active = true;
  return 0;
}

static int bcmf_window(struct bcmf_sdio_bus_s *bus, uint32_t address)
{
  uint32_t window = address & BCMF_WINDOW_MASK;
  unsigned int i;
  int ret;

  if (bus->window_valid && bus->window == window)
    {
      return 0;
    }

  /* Publish a cache entry only after all three writes/readbacks succeeded.
   * After a partial selector change the next operation rewrites all bytes.
   */

  bus->window_valid = false;
  for (i = 0; i < 3; i++)
    {
      uint8_t value = (uint8_t)(window >> (8u * (i + 1u)));
      uint8_t actual = 0;

      ret = bcmf_byte(bus, true, BCMF_WINDOW_REGISTER + i, &value);
      if (ret == 0)
        {
          ret = bcmf_byte(bus, false, BCMF_WINDOW_REGISTER + i, &actual);
        }

      if (ret < 0 || actual != value)
        {
          return ret < 0 ? ret : -EIO;
        }
    }

  bus->window = window;
  bus->window_valid = true;
  return 0;
}

int bcmf_sdio_bus_end(struct bcmf_sdio_bus_s *bus)
{
  unsigned int i;
  int error = 0;

  if (bus == NULL || !bus->active)
    {
      return -EINVAL;
    }

  bus->window_valid = false;
  for (i = 0; i < 3; i++)
    {
      uint8_t value = bus->saved_window[i];
      uint8_t actual = 0;
      int ret = bcmf_byte(bus, true, BCMF_WINDOW_REGISTER + i, &value);

      if (ret == 0)
        {
          ret = bcmf_byte(bus, false, BCMF_WINDOW_REGISTER + i, &actual);
        }

      if (ret < 0 || actual != value)
        {
          error = -EUCLEAN;
        }
    }

  /* Keep the snapshot available for an explicit cleanup retry. */

  bus->active = error != 0;
  return error;
}

static int bcmf_transfer(struct bcmf_sdio_bus_s *bus, bool write,
                          uint32_t address, void *buffer, size_t length,
                          bool register32)
{
  uint8_t *data = buffer;
  int ret;

  if (bus == NULL || !bus->active)
    {
      return -EINVAL;
    }

  bus->bytes_done = 0;
  bus->last_flags = 0;
  if (buffer == NULL || length == 0 ||
      (uint64_t)length > (uint64_t)UINT32_MAX - address + 1u ||
      (register32 && ((address & 3u) != 0 || length != 4u)))
    {
      return -EINVAL;
    }

  while (length > 0)
    {
      uint32_t offset = address & (BCMF_WINDOW_SIZE - 1u);
      size_t chunk = BCMF_WINDOW_SIZE - offset;
      size_t block_size = 0;
      uint8_t flags = 0;

      if (chunk > length)
        {
          chunk = length;
        }

      if (chunk > BCMF_BYTE_LIMIT)
        {
          chunk = BCMF_BYTE_LIMIT;
        }

      /* Use the caller's current FBR block size for full memory blocks.
       * BCM43455 rejects the byte-mode count-zero encoding of 512 bytes;
       * byte tails therefore never exceed 256. Do not pad beyond the
       * requested memory range. Register accesses remain four-byte mode.
       */

      if (!register32 && bus->block_size != 0 &&
          chunk >= bus->block_size && (offset & 3u) == 0)
        {
          block_size = bus->block_size;
          chunk -= chunk % block_size;
          if (chunk / block_size > 511u)
            {
              chunk = block_size * 511u;
            }
        }
      else if (chunk > BCMF_BYTE_FALLBACK)
        {
          chunk = BCMF_BYTE_FALLBACK;
        }

      ret = bcmf_window(bus, address);
      if (ret < 0)
        {
          return ret;
        }

      /* Both RAM transfers and aligned register accesses use the OCP
       * 32-bit aperture (Linux brcmf_sdiod_ramrw). The lower aperture is
       * not a byte-addressable substitute for BCM43455 TCM.
       */

      offset |= BCMF_ACCESS_32;

      if (write)
        {
          ret = sdhci_sdio_write_extended(bus->host, 1, offset, data,
                                          chunk, block_size, true, &flags);
        }
      else
        {
          ret = sdhci_sdio_read_extended(bus->host, 1, offset, data,
                                         chunk, block_size, true, &flags);
        }

      bus->last_flags = flags;
      if (ret < 0 || flags != 0)
        {
          bus->window_valid = false;
          return ret < 0 ? ret : -EIO;
        }

      bus->bytes_done += chunk;
      data += chunk;
      length -= chunk;
      if (length != 0)
        {
          address += (uint32_t)chunk;
        }
    }

  return 0;
}

int bcmf_sdio_read_memory(struct bcmf_sdio_bus_s *bus, uint32_t address,
                          void *buffer, size_t length)
{
  return bcmf_transfer(bus, false, address, buffer, length, false);
}

int bcmf_sdio_write_memory(struct bcmf_sdio_bus_s *bus, uint32_t address,
                           const void *buffer, size_t length)
{
  return bcmf_transfer(bus, true, address, (void *)buffer, length, false);
}

int bcmf_sdio_read32(struct bcmf_sdio_bus_s *bus, uint32_t address,
                     uint32_t *value)
{
  uint8_t data[4];
  int ret;

  if (value == NULL)
    {
      return -EINVAL;
    }

  ret = bcmf_transfer(bus, false, address, data, sizeof(data), true);
  if (ret == 0)
    {
      *value = (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
               ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
    }

  return ret;
}

int bcmf_sdio_write32(struct bcmf_sdio_bus_s *bus, uint32_t address,
                      uint32_t value)
{
  uint8_t data[4] =
    {
      (uint8_t)value, (uint8_t)(value >> 8),
      (uint8_t)(value >> 16), (uint8_t)(value >> 24)
    };

  return bcmf_transfer(bus, true, address, data, sizeof(data), true);
}

int bcmf43455_probe(struct bcmf_sdio_bus_s *bus,
                    struct bcmf43455_chip_s *chip)
{
  int ret;

  if (chip == NULL)
    {
      return -EINVAL;
    }

  memset(chip, 0, sizeof(*chip));
  ret = bcmf_sdio_read32(bus, BCMF_CHIPCOMMON, &chip->id);
  if (ret < 0)
    {
      return ret;
    }

  if ((chip->id & 0xffffu) != 0x4345u ||
      ((chip->id >> 16) & 0x0fu) != 6u || (chip->id >> 28) != 1u)
    {
      return -ENODEV;
    }

  ret = bcmf_sdio_read32(bus, BCMF_IOCTL, &chip->ioctl_before);
  if (ret == 0)
    {
      ret = bcmf_sdio_read32(bus, BCMF_RESET, &chip->reset_before);
    }

  if (ret == 0 && (chip->reset_before & ~1u) != 0)
    {
      ret = -EPROTO;
    }

  chip->identified = ret == 0;
  chip->ram_base = BCMF_RAM_BASE;
  return ret;
}

static int bcmf_checked_write(struct bcmf_sdio_bus_s *bus,
                               uint32_t address, uint32_t value)
{
  uint32_t actual = 0;
  int ret = bcmf_sdio_write32(bus, address, value);

  if (ret == 0)
    {
      bus->host->ops.delay_us(bus->host->ops.context, 10);
      ret = bcmf_sdio_read32(bus, address, &actual);
    }

  return ret < 0 ? ret : actual == value ? 0 : -EIO;
}

int bcmf43455_hold_reset(struct bcmf_sdio_bus_s *bus,
                         struct bcmf43455_chip_s *chip)
{
  int ret;

  if (chip == NULL || !chip->identified)
    {
      return -EINVAL;
    }

  chip->touched = true;
  chip->passive = false;
  ret = bcmf_checked_write(bus, BCMF_IOCTL, BCMF_HALT | BCMF_FGC | BCMF_CLK);
  if (ret == 0)
    {
      ret = bcmf_checked_write(bus, BCMF_RESET, 1u);
    }

  return ret;
}

int bcmf43455_prepare(struct bcmf_sdio_bus_s *bus,
                      struct bcmf43455_chip_s *chip)
{
  uint32_t cap;
  uint32_t saved_index;
  uint32_t size = 0;
  unsigned int banks;
  unsigned int i;
  int restore;
  int ret;

  if (chip == NULL || !chip->identified || chip->touched)
    {
      return -EINVAL;
    }

  ret = bcmf43455_hold_reset(bus, chip);
  if (ret == 0)
    {
      ret = bcmf_checked_write(bus, BCMF_RESET, 0);
    }

  if (ret == 0)
    {
      ret = bcmf_checked_write(bus, BCMF_IOCTL, BCMF_HALT | BCMF_CLK);
    }

  if (ret == 0)
    {
      ret = bcmf_sdio_read32(bus, BCMF_CR4_CAP, &cap);
    }

  if (ret < 0)
    {
      return ret;
    }

  banks = (cap & 0x0fu) + ((cap >> 4) & 0x0fu);
  if (banks == 0 || banks > 30u)
    {
      return -EPROTO;
    }

  ret = bcmf_sdio_read32(bus, BCMF_CR4_BANKIDX, &saved_index);
  if (ret < 0)
    {
      return ret;
    }

  for (i = 0; i < banks; i++)
    {
      uint32_t info = 0;

      ret = bcmf_checked_write(bus, BCMF_CR4_BANKIDX, i);
      if (ret == 0)
        {
          ret = bcmf_sdio_read32(bus, BCMF_CR4_BANKINFO, &info);
        }

      if (ret < 0)
        {
          break;
        }

      size += ((info & 0x7fu) + 1u) *
              ((info & 0x200u) != 0 ? 1024u : 8192u);
    }

  restore = bcmf_checked_write(bus, BCMF_CR4_BANKIDX, saved_index);
  if (restore < 0)
    {
      return -EUCLEAN;
    }

  if (ret < 0)
    {
      return ret;
    }

  if (size != BCMF_RAM_SIZE)
    {
      return -EPROTO;
    }

  chip->ram_size = size;
  chip->passive = true;
  return 0;
}

int bcmf43455_restore(struct bcmf_sdio_bus_s *bus,
                      struct bcmf43455_chip_s *chip)
{
  int ret;

  if (chip == NULL || !chip->identified || !chip->touched ||
      (chip->reset_before == 0 && (chip->ioctl_before & BCMF_HALT) == 0))
    {
      return -EINVAL;
    }

  ret = bcmf43455_hold_reset(bus, chip);
  if (ret == 0 && chip->reset_before == 0)
    {
      ret = bcmf_checked_write(bus, BCMF_IOCTL,
                                chip->ioctl_before | BCMF_FGC | BCMF_CLK);
      if (ret == 0)
        {
          ret = bcmf_checked_write(bus, BCMF_RESET, 0);
        }
    }

  if (ret == 0)
    {
      ret = bcmf_checked_write(bus, BCMF_IOCTL, chip->ioctl_before);
    }

  return ret;
}

int bcmf43455_start(struct bcmf_sdio_bus_s *bus,
                    struct bcmf43455_chip_s *chip,
                    const uint8_t reset_vector[4])
{
  int ret;

  if (chip == NULL || !chip->identified || !chip->passive ||
      reset_vector == NULL)
    {
      return -EINVAL;
    }

  ret = bcmf_sdio_write32(bus, 0x18004020u, UINT32_MAX);
  if (ret == 0)
    {
      ret = bcmf_sdio_write_memory(bus, 0, reset_vector, 4);
    }

  if (ret == 0)
    {
      ret = bcmf43455_hold_reset(bus, chip);
    }

  if (ret == 0)
    {
      ret = bcmf_checked_write(bus, BCMF_RESET, 0);
    }

  if (ret == 0)
    {
      ret = bcmf_checked_write(bus, BCMF_IOCTL, BCMF_CLK);
    }

  return ret;
}
