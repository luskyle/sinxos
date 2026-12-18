/****************************************************************************
 * tests/wireless/test_firmware.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/wireless/bcmf_firmware.h"

static uint8_t ram[819200];
static uint8_t code[1031];
static uint8_t nvram[64];
static struct sdhci_sdio_host_s host;
static struct bcmf_sdio_bus_s bus;
static struct bcmf43455_chip_s chip;
static struct bcmf_firmware_image_s image;
static struct bcmf_firmware_result_s result;
static unsigned int writes;
static unsigned int feeds;
static unsigned int starts;
static unsigned int pauses;
static unsigned int fail_write;
static unsigned int fail_feed;
static int corrupt_read;
static int token_ignored;
static int no_ht;
static int no_f2;
static int byte_error;
static int start_error;
static int no_mail;
static uint8_t enabled;
static uint32_t mail;

static void delay(void *context, unsigned int usec)
{
  (void)context;
  assert(usec == 10000);
  pauses++;
}

static int feed(void *context)
{
  assert(context == &bus);
  feeds++;
  return feeds == fail_feed ? -EIO : 0;
}

static struct bcmf_firmware_ops_s ops = { .keepalive = feed, .context = &bus };

static void seed(void)
{
  size_t i;

  memset(ram, 0, sizeof(ram));
  memset(&host, 0, sizeof(host));
  memset(&bus, 0, sizeof(bus));
  memset(&chip, 0, sizeof(chip));
  memset(&result, 0, sizeof(result));
  memset(nvram, 0, sizeof(nvram));
  memcpy(nvram, "boardtype=0x6e4\0devid=0x43ab\0", 28);
  for (i = 0; i < sizeof(code); i++)
    {
      code[i] = (uint8_t)(i * 37 + 13);
    }

  host.ops.delay_us = delay;
  bus.host = &host;
  bus.active = true;
  chip.identified = true;
  chip.passive = true;
  chip.ram_base = 0x198000;
  chip.ram_size = sizeof(ram);
  image.firmware = code;
  image.firmware_size = sizeof(code);
  image.nvram = nvram;
  image.nvram_size = sizeof(nvram);
  writes = feeds = starts = pauses = fail_write = fail_feed = 0;
  corrupt_read = token_ignored = no_ht = no_f2 = byte_error = 0;
  start_error = no_mail = 0;
  enabled = 2;
  mail = 0x0004000a;
}

int bcmf_sdio_write_memory(struct bcmf_sdio_bus_s *b, uint32_t address,
                           const void *buffer, size_t length)
{
  assert(b == &bus && length <= 512 && length > 0 && length % 4 == 0);
  assert(address >= chip.ram_base &&
         (uint64_t)address + length <= chip.ram_base + sizeof(ram));
  writes++;
  if (writes == fail_write)
    {
      return -ETIMEDOUT;
    }

  memcpy(ram + address - chip.ram_base, buffer, length);
  return 0;
}

int bcmf_sdio_read_memory(struct bcmf_sdio_bus_s *b, uint32_t address,
                          void *buffer, size_t length)
{
  assert(b == &bus && length <= 512 && length % 4 == 0);
  memcpy(buffer, ram + address - chip.ram_base, length);
  if (corrupt_read)
    {
      ((uint8_t *)buffer)[length - 1] ^= 1;
    }

  return 0;
}

int bcmf_sdio_write32(struct bcmf_sdio_bus_s *b, uint32_t address,
                      uint32_t value)
{
  unsigned int i;

  assert(b == &bus);
  if (address == chip.ram_base + sizeof(ram) - 4)
    {
      if (!token_ignored)
        {
          for (i = 0; i < 4; i++)
            {
              ram[sizeof(ram) - 4 + i] = (uint8_t)(value >> (8 * i));
            }
        }
    }
  else
    {
      assert(address == 0x18004024 || address == 0x18004048 ||
             address == 0x18004040 || address == 0x18004020);
      if (address == 0x18004048)
        {
          assert(value == 4u << 16);
        }
    }

  return 0;
}

int bcmf_sdio_read32(struct bcmf_sdio_bus_s *b, uint32_t address,
                     uint32_t *value)
{
  assert(b == &bus);
  if (address == chip.ram_base + sizeof(ram) - 4)
    {
      const uint8_t *p = ram + sizeof(ram) - 4;

      *value = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
               ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    }
  else
    {
      assert(address == 0x1800404c);
      *value = no_mail ? 0 : mail;
    }

  return 0;
}

int bcmf43455_start(struct bcmf_sdio_bus_s *b,
                    struct bcmf43455_chip_s *c, const uint8_t vector[4])
{
  assert(b == &bus && c == &chip && c->passive);
  assert(memcmp(vector, code, 4) == 0);
  starts++;
  chip.passive = false;
  return start_error;
}

int sdhci_sdio_read_byte(struct sdhci_sdio_host_s *h,
                         unsigned int function, uint32_t address,
                         uint8_t *value, uint8_t *flags)
{
  assert(h == &host);
  *flags = byte_error ? 1 : 0;
  if (function == 1 && address == 0x1000e)
    {
      *value = no_ht ? 0x40 : 0xc0;
    }
  else
    {
      assert(function == 0 && (address == 2 || address == 3));
      *value = address == 2 ? enabled : no_f2 ? 2 : 6;
    }

  return 0;
}

int sdhci_sdio_write_byte(struct sdhci_sdio_host_s *h,
                          unsigned int function, uint32_t address,
                          uint8_t value, uint8_t *flags)
{
  assert(h == &host);
  *flags = byte_error ? 1 : 0;
  if (function == 1 && address == 0x1000e)
    {
      assert(value == 0x10 || value == 2);
    }
  else
    {
      assert(function == 0 && address == 2);
      enabled = value;
    }

  return 0;
}

static void test_load(void)
{
  seed();
  assert(bcmf_firmware_load(&bus, &chip, &image, &ops, &result) == 0);
  assert(result.loaded && !result.running && result.stage == 4);
  assert(result.uploaded == 1095 && result.verified == 1095);
  assert(memcmp(ram, code, sizeof(code)) == 0);
  assert(ram[1031] == 0 && ram[1032] == 0);
  assert(memcmp(ram + sizeof(ram) - 68, nvram, 64) == 0);
  assert(result.token == 0xffef0010 && feeds == 4 && writes == 4);
  assert(result.nvram_address == 0x25ffbc);
  assert(bcmf_firmware_start(&bus, &chip, &image, &ops, &result) == 0);
  assert(result.running && result.function2_ready && result.protocol_ready);
  assert(result.stage == 8 && enabled == 6 && starts == 1 && pauses == 0);
}

static void test_validation(void)
{
  unsigned int i;

  for (i = 0; i < 7; i++)
    {
      seed();
      if (i == 0) image.firmware_size = SIZE_MAX;
      if (i == 1) image.firmware_size = sizeof(ram);
      if (i == 2) image.nvram_size = 63;
      if (i == 3) image.nvram_size = sizeof(ram);
      if (i == 4) memset(nvram, 'a', sizeof(nvram));
      if (i == 5) nvram[63] = 'x';
      if (i == 6) memset(code, 0, 4);
      assert(bcmf_firmware_load(&bus, &chip, &image, &ops, &result) == -EINVAL);
      assert(writes == 0 && starts == 0 && feeds == 0);
    }
}

static void test_failures(void)
{
  seed();
  fail_write = 2;
  assert(bcmf_firmware_load(&bus, &chip, &image, &ops, &result) == -ETIMEDOUT);
  assert(result.uploaded == 512 && result.verified == 512 && !result.loaded);
  assert(chip.passive && starts == 0);

  seed();
  fail_feed = 2;
  assert(bcmf_firmware_load(&bus, &chip, &image, &ops, &result) == -EIO);
  assert(result.uploaded == 512 && result.verified == 512 && writes == 1);

  seed();
  corrupt_read = 1;
  assert(bcmf_firmware_load(&bus, &chip, &image, &ops, &result) == -EILSEQ);
  assert(result.uploaded == 512 && result.verified == 0);

  seed();
  token_ignored = 1;
  assert(bcmf_firmware_load(&bus, &chip, &image, &ops, &result) == -EILSEQ);
  assert(!result.loaded && result.stage == 4);
}

static void test_start_failures(void)
{
  unsigned int i;

  for (i = 0; i < 7; i++)
    {
      int expected = i < 3 ? -ETIMEDOUT : i == 3 ? -EPROTO :
                     i == 4 ? -EIO : i == 5 ? -EBUSY : -EIO;

      seed();
      assert(bcmf_firmware_load(&bus, &chip, &image, &ops, &result) == 0);
      if (i == 0) no_ht = 1;
      if (i == 1) no_f2 = 1;
      if (i == 2) no_mail = 1;
      if (i == 3) mail = 0x0003000a;
      if (i == 4) mail = 0x00040010;
      if (i == 5) enabled = 6;
      if (i == 6) byte_error = 1;
      assert(bcmf_firmware_start(&bus, &chip, &image, &ops, &result) ==
             expected);
      assert(!result.protocol_ready && starts == 1);
      assert(pauses <= 200);
    }

  seed();
  assert(bcmf_firmware_load(&bus, &chip, &image, &ops, &result) == 0);
  start_error = -EIO;
  assert(bcmf_firmware_start(&bus, &chip, &image, &ops, &result) == -EIO);
  assert(!result.running && starts == 1);
}

int main(void)
{
  test_load();
  test_validation();
  test_failures();
  test_start_failures();
  puts("BCM43455 firmware upload/startup tests passed");
  return 0;
}
