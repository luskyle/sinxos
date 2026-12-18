/****************************************************************************
 * drivers/wireless/bcmf_firmware.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Firmware layout and CR4 activation checked against Apache NuttX
 * nuttx-12.9.0 bcmf_core.c. HT/Function 2/mailbox negotiation checked
 * against Linux v6.12 brcmfmac sdio.c and NuttX bcmf_sdio_core.h.
 * This file contains no firmware or Linux source.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcmf_firmware.h"

#define BCMF_SDIO_CORE     0x18004000u
#define BCMF_INTSTATUS   (BCMF_SDIO_CORE + 0x20u)
#define BCMF_HOSTINTMASK (BCMF_SDIO_CORE + 0x24u)
#define BCMF_TOSBMAIL    (BCMF_SDIO_CORE + 0x40u)
#define BCMF_TOSBDATA    (BCMF_SDIO_CORE + 0x48u)
#define BCMF_TOHOSTDATA  (BCMF_SDIO_CORE + 0x4cu)
#define BCMF_CHIPCLK      0x1000eu

static int firmware_feed(const struct bcmf_firmware_ops_s *ops)
{
  return ops->keepalive(ops->context);
}

static int firmware_upload(struct bcmf_sdio_bus_s *bus, uint32_t address,
                             const uint8_t *data, size_t length,
                             const struct bcmf_firmware_ops_s *ops,
                             struct bcmf_firmware_result_s *result)
{
  uint8_t writebuf[512];
  uint8_t readbuf[512];
  size_t offset = 0;
  int ret;

  while (offset < length)
    {
      size_t chunk = length - offset;
      size_t transfer;

      if (chunk > sizeof(writebuf))
        {
          chunk = sizeof(writebuf);
        }

      transfer = (chunk + 3u) & ~(size_t)3u;
      memset(writebuf, 0, transfer);
      memcpy(writebuf, data + offset, chunk);
      ret = firmware_feed(ops);
      if (ret < 0)
        {
          return ret;
        }

      ret = bcmf_sdio_write_memory(bus, address + (uint32_t)offset,
                                   writebuf, transfer);
      if (ret < 0)
        {
          return ret;
        }

      result->uploaded += chunk;
      ret = bcmf_sdio_read_memory(bus, address + (uint32_t)offset,
                                  readbuf, transfer);
      if (ret < 0)
        {
          return ret;
        }

      if (memcmp(writebuf, readbuf, transfer) != 0)
        {
          return -EILSEQ;
        }

      result->verified += chunk;
      offset += chunk;
    }

  return 0;
}

static int firmware_validate(const struct bcmf_firmware_image_s *image,
                               const struct bcmf43455_chip_s *chip)
{
  size_t i;
  bool terminated = false;

  if (image == NULL || image->firmware == NULL || image->firmware_size < 4 ||
      image->nvram == NULL || image->nvram_size < 4 ||
      image->nvram_size > 65536u || (image->nvram_size & 3u) != 0 ||
      chip->ram_size < image->nvram_size + 4u ||
      image->firmware_size > chip->ram_size - image->nvram_size - 4u ||
      ((image->firmware_size + 3u) & ~(size_t)3u) >
        chip->ram_size - image->nvram_size - 4u)
    {
      return -EINVAL;
    }

  if (memcmp(image->firmware, "\0\0\0\0", 4) == 0 ||
      memcmp(image->firmware, "\xff\xff\xff\xff", 4) == 0)
    {
      return -EINVAL;
    }

  for (i = 0; i + 1u < image->nvram_size; i++)
    {
      if (image->nvram[i] == 0 && image->nvram[i + 1u] == 0)
        {
          terminated = true;
          break;
        }
    }

  if (!terminated || i == 0)
    {
      return -EINVAL;
    }

  for (; i < image->nvram_size; i++)
    {
      if (image->nvram[i] != 0)
        {
          return -EINVAL;
        }
    }

  return 0;
}

int bcmf_firmware_load(struct bcmf_sdio_bus_s *bus,
                       struct bcmf43455_chip_s *chip,
                       const struct bcmf_firmware_image_s *image,
                       const struct bcmf_firmware_ops_s *ops,
                       struct bcmf_firmware_result_s *result)
{
  uint32_t actual;
  int ret;

  if (bus == NULL || !bus->active || chip == NULL || !chip->identified ||
      !chip->passive || chip->ram_base != 0x198000u ||
      chip->ram_size != 800u * 1024u || ops == NULL ||
      ops->keepalive == NULL || result == NULL)
    {
      return -EINVAL;
    }

  memset(result, 0, sizeof(*result));
  result->stage = 1;
  ret = firmware_validate(image, chip);
  if (ret < 0)
    {
      return ret;
    }

  result->nvram_address = chip->ram_base + chip->ram_size - 4u -
                          (uint32_t)image->nvram_size;
  result->stage = 2;
  ret = firmware_upload(bus, chip->ram_base, image->firmware,
                         image->firmware_size, ops, result);
  if (ret == 0)
    {
      result->stage = 3;
      ret = firmware_upload(bus, result->nvram_address, image->nvram,
                             image->nvram_size, ops, result);
    }

  if (ret == 0)
    {
      uint32_t words = (uint32_t)image->nvram_size / 4u;

      result->stage = 4;
      result->token = ((~words & 0xffffu) << 16) | words;
      ret = bcmf_sdio_write32(bus, chip->ram_base + chip->ram_size - 4u,
                              result->token);
      if (ret == 0)
        {
          ret = bcmf_sdio_read32(bus, chip->ram_base + chip->ram_size - 4u,
                                 &actual);
          if (ret == 0 && actual != result->token)
            {
              ret = -EILSEQ;
            }
        }
    }

  result->loaded = ret == 0;
  return ret;
}

static int firmware_byte(struct bcmf_sdio_bus_s *bus, bool write,
                           unsigned int function, uint32_t address,
                           uint8_t *value)
{
  uint8_t flags = 0;
  int ret = write ?
            sdhci_sdio_write_byte(bus->host, function, address, *value, &flags) :
            sdhci_sdio_read_byte(bus->host, function, address, value, &flags);

  return ret < 0 ? ret : flags != 0 ? -EIO : 0;
}

static int firmware_pause(struct bcmf_sdio_bus_s *bus,
                            const struct bcmf_firmware_ops_s *ops)
{
  int ret = firmware_feed(ops);

  if (ret == 0)
    {
      bus->host->ops.delay_us(bus->host->ops.context, 10000);
    }

  return ret;
}

int bcmf_firmware_start(struct bcmf_sdio_bus_s *bus,
                        struct bcmf43455_chip_s *chip,
                        const struct bcmf_firmware_image_s *image,
                        const struct bcmf_firmware_ops_s *ops,
                        struct bcmf_firmware_result_s *result)
{
  uint8_t value;
  unsigned int attempt;
  int ret;

  if (bus == NULL || !bus->active || chip == NULL || !chip->passive ||
      !chip->identified || image == NULL || ops == NULL ||
      ops->keepalive == NULL || result == NULL || !result->loaded ||
      result->running)
    {
      return -EINVAL;
    }

  if (firmware_validate(image, chip) < 0 ||
      result->uploaded != image->firmware_size + image->nvram_size ||
      result->verified != result->uploaded)
    {
      return -EINVAL;
    }

  result->stage = 5;
  ret = firmware_feed(ops);
  if (ret == 0)
    {
      ret = bcmf43455_start(bus, chip, image->firmware);
    }

  if (ret < 0)
    {
      return ret;
    }

  result->running = true;
  result->stage = 6;
  value = 0x10u;
  ret = firmware_byte(bus, true, 1, BCMF_CHIPCLK, &value);
  for (attempt = 0; ret == 0 && attempt < 200u; attempt++)
    {
      ret = firmware_byte(bus, false, 1, BCMF_CHIPCLK, &result->clock);
      if (ret == 0 && (result->clock & 0xc0u) == 0xc0u)
        {
          break;
        }

      if (ret == 0)
        {
          ret = firmware_pause(bus, ops);
        }
    }

  if (ret == 0 && attempt == 200u)
    {
      ret = -ETIMEDOUT;
    }

  if (ret == 0)
    {
      value = 2u;
      ret = firmware_byte(bus, true, 1, BCMF_CHIPCLK, &value);
    }

  if (ret == 0)
    {
      result->stage = 7;
      ret = bcmf_sdio_write32(bus, BCMF_HOSTINTMASK, 0);
    }

  if (ret == 0)
    {
      ret = bcmf_sdio_write32(bus, BCMF_TOSBDATA, 4u << 16);
    }

  if (ret == 0)
    {
      ret = firmware_byte(bus, false, 0, 2u, &value);
      if (ret == 0 && (value & 4u) != 0)
        {
          ret = -EBUSY;
        }
    }

  if (ret == 0)
    {
      value |= 4u;
      ret = firmware_byte(bus, true, 0, 2u, &value);
    }

  for (attempt = 0; ret == 0 && attempt < 200u; attempt++)
    {
      ret = firmware_byte(bus, false, 0, 3u, &result->ready);
      if (ret == 0 && (result->ready & 4u) != 0)
        {
          result->function2_ready = true;
          break;
        }

      if (ret == 0)
        {
          ret = firmware_pause(bus, ops);
        }
    }

  if (ret == 0 && attempt == 200u)
    {
      ret = -ETIMEDOUT;
    }

  result->stage = ret == 0 ? 8u : result->stage;
  for (attempt = 0; ret == 0 && attempt < 200u; attempt++)
    {
      ret = bcmf_sdio_read32(bus, BCMF_TOHOSTDATA, &result->mailbox);
      if (ret == 0 && (result->mailbox & 0x10u) != 0)
        {
          ret = -EIO;
        }

      if (ret == 0 && (result->mailbox & 0x0au) != 0)
        {
          if (((result->mailbox >> 16) & 0xffu) != 4u)
            {
              ret = -EPROTO;
            }
          else
            {
              ret = bcmf_sdio_write32(bus, BCMF_TOSBMAIL, 2u);
              if (ret == 0)
                {
                  ret = bcmf_sdio_write32(bus, BCMF_INTSTATUS, 0x80u);
                }

              result->protocol_ready = ret == 0;
            }

          break;
        }

      if (ret == 0)
        {
          ret = firmware_pause(bus, ops);
        }
    }

  if (ret == 0 && attempt == 200u)
    {
      ret = -ETIMEDOUT;
    }

  return ret;
}
