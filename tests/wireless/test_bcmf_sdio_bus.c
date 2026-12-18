/****************************************************************************
 * tests/wireless/test_bcmf_sdio_bus.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/wireless/bcmf_sdio_bus.h"

struct model_s
{
  uint8_t selector[3];
  uint8_t ram[800 * 1024];
  uint32_t chip;
  uint32_t ioctl;
  uint32_t reset;
  uint32_t cap;
  uint32_t bank;
  uint8_t vector[4];
  uint32_t intstatus;
  unsigned int block_size;
  unsigned int byte_reads;
  unsigned int byte_writes;
  unsigned int transfers;
  unsigned int register_writes;
  unsigned int fail_byte_read;
  unsigned int fail_byte_write;
  unsigned int fail_transfer;
  unsigned int bad_selector;
  unsigned int fail_register_write;
  uint8_t transfer_flags;
  int reject_unaligned_byte;
  int ignore_reset;
  int bad_geometry;
};

static struct model_s model;
static struct sdhci_sdio_host_s host;

static uint32_t unused_read(void *context, unsigned int offset)
{
  (void)context;
  (void)offset;
  assert(0);
  return 0;
}

static void unused_write(void *context, unsigned int offset, uint32_t value)
{
  (void)context;
  (void)offset;
  (void)value;
  assert(0);
}

static void delay(void *context, unsigned int usec)
{
  (void)context;
  assert(usec > 0 && usec <= 10000);
}

static void seed(void)
{
  memset(&model, 0, sizeof(model));
  memset(&host, 0, sizeof(host));
  host.ops.read = unused_read;
  host.ops.write = unused_write;
  host.ops.delay_us = delay;
  model.selector[0] = 0x80;
  model.selector[1] = 0x34;
  model.selector[2] = 0x12;
  model.chip = 0x15264345;
  model.reset = 1;
  model.cap = 0x23;
  model.bank = 3;
  model.block_size = 4;
}

int sdhci_sdio_read_byte(struct sdhci_sdio_host_s *h,
                         unsigned int function, uint32_t address,
                         uint8_t *value, uint8_t *flags)
{
  assert(h == &host);
  assert((function == 1 && address >= 0x1000a && address <= 0x1000c) ||
         (function == 0 && address >= 0x110 && address <= 0x111));
  model.byte_reads++;
  *flags = 0;
  if (model.fail_byte_read == model.byte_reads)
    {
      return -ETIMEDOUT;
    }

  *value = function == 0 ?
           (uint8_t)(model.block_size >> (8u * (address - 0x110))) :
           model.selector[address - 0x1000a];
  return 0;
}

int sdhci_sdio_write_byte(struct sdhci_sdio_host_s *h,
                          unsigned int function, uint32_t address,
                          uint8_t value, uint8_t *flags)
{
  assert(h == &host && function == 1);
  assert(address >= 0x1000a && address <= 0x1000c);
  model.byte_writes++;
  *flags = 0;
  if (model.fail_byte_write == model.byte_writes)
    {
      return -EIO;
    }

  if (model.bad_selector != model.byte_writes)
    {
      model.selector[address - 0x1000a] = value;
    }

  return 0;
}

static uint32_t reg_read(uint32_t address)
{
  switch (address)
    {
      case 0x18000000: return model.chip;
      case 0x18102408: return model.ioctl;
      case 0x18102800: return model.reset;
      case 0x18002004: return model.cap;
      case 0x18002040: return model.bank;
      case 0x18002044:
        assert(model.bank < 5);
        return model.bad_geometry ? 0 : model.bank == 4 ? 35 : 15;
      default: assert(0); return 0;
    }
}

static int reg_write(uint32_t address, uint32_t value)
{
  model.register_writes++;
  if (model.register_writes == model.fail_register_write)
    {
      return -EIO;
    }

  switch (address)
    {
      case 0x18102408: model.ioctl = value; break;
      case 0x18102800:
        if (!model.ignore_reset)
          {
            model.reset = value;
          }
        break;
      case 0x18002040: model.bank = value; break;
      case 0x18004020: model.intstatus &= ~value; break;
      default: assert(0);
    }

  return 0;
}

static int transfer(int write, uint32_t address, void *buffer, size_t length)
{
  uint8_t *bytes = buffer;
  uint32_t base = ((uint32_t)model.selector[0] << 8) |
                  ((uint32_t)model.selector[1] << 16) |
                  ((uint32_t)model.selector[2] << 24);
  uint32_t target = base + (address & 0x7fff);
  size_t i;

  assert(length > 0 && length <= 512);
  assert((address & 0x7fff) + length <= 0x8000);
  assert((address & 0x8000) != 0);
  if (target >= 0x18000000 && target < 0x18103000)
    {
      uint32_t value = 0;
      assert(length == 4 && (target & 3) == 0);
      if (write)
        {
          value = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
                  ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
          return reg_write(target, value);
        }

      value = reg_read(target);
      for (i = 0; i < 4; i++)
        {
          bytes[i] = (uint8_t)(value >> (8 * i));
        }

      return 0;
    }

  if (target == 0 && length == 4)
    {
      if (write)
        {
          memcpy(model.vector, buffer, 4);
        }
      else
        {
          memcpy(buffer, model.vector, 4);
        }
    }
  else if (target >= 0x198000 && (uint64_t)target + length <= 0x260000)
    {
      if (write)
        {
          memcpy(model.ram + target - 0x198000, buffer, length);
        }
      else
        {
          memcpy(buffer, model.ram + target - 0x198000, length);
        }
    }
  else
    {
      assert(!write && target >= 0xffff0000);
      for (i = 0; i < length; i++)
        {
          bytes[i] = (uint8_t)(target + i);
        }
    }

  return 0;
}

static int extended(int write, struct sdhci_sdio_host_s *h,
                     unsigned int function, uint32_t address,
                     void *buffer, size_t length, size_t block_size,
                     bool increment, uint8_t *flags)
{
  assert(h == &host && function == 1 && increment);
  assert(block_size == 0 || (block_size == model.block_size &&
         length % block_size == 0 && length / block_size <= 511));
  assert(block_size != 0 || length <= 256);
  model.transfers++;
  *flags = 0;
  if (model.reject_unaligned_byte && block_size == 0 && length >= 64 &&
      (address & 63u) != 0)
    {
      *flags = 1;
      return 0;
    }
  if (model.transfers == model.fail_transfer)
    {
      *flags = model.transfer_flags;
      return *flags == 0 ? -ETIMEDOUT : 0;
    }

  return transfer(write, address, buffer, length);
}

int sdhci_sdio_read_extended(struct sdhci_sdio_host_s *h,
                             unsigned int function, uint32_t address,
                             void *buffer, size_t length, size_t block_size,
                             bool increment, uint8_t *flags)
{
  return extended(0, h, function, address, buffer, length, block_size,
                   increment, flags);
}

int sdhci_sdio_write_extended(struct sdhci_sdio_host_s *h,
                              unsigned int function, uint32_t address,
                              const void *buffer, size_t length,
                              size_t block_size, bool increment,
                              uint8_t *flags)
{
  return extended(1, h, function, address, (void *)buffer, length, block_size,
                   increment, flags);
}

static void test_memory(void)
{
  struct bcmf_sdio_bus_s bus = { 0 };
  uint8_t expected[1031];
  uint8_t actual[1031];
  unsigned int i;
  unsigned int writes;

  seed();
  assert(bcmf_sdio_bus_begin(&bus, &host) == 0);
  assert(bcmf_sdio_bus_begin(&bus, &host) == -EBUSY);
  for (i = 0; i < sizeof(expected); i++)
    {
      expected[i] = (uint8_t)(i ^ (i >> 8));
    }

  assert(bcmf_sdio_write_memory(&bus, 0x19fff5, expected,
                                sizeof(expected)) == 0);
  assert(bus.bytes_done == sizeof(expected) && model.transfers == 3);
  assert(bcmf_sdio_read_memory(&bus, 0x19fff5, actual, sizeof(actual)) == 0);
  assert(memcmp(expected, actual, sizeof(actual)) == 0);
  writes = model.byte_writes;
  assert(bcmf_sdio_read_memory(&bus, 0x1a0100, actual, 7) == 0);
  assert(model.byte_writes == writes);
  assert(bcmf_sdio_read_memory(&bus, 0xfffffff0, actual, 16) == 0);
  assert(bus.bytes_done == 16 && actual[15] == 0xff);
  writes = model.transfers;
  assert(bcmf_sdio_read_memory(&bus, 0xfffffff0, actual, 17) == -EINVAL);
  assert(bcmf_sdio_read_memory(&bus, 0, actual, SIZE_MAX) == -EINVAL);
  assert(bcmf_sdio_read_memory(&bus, 0, actual, 0) == -EINVAL);
  assert(bcmf_sdio_read_memory(&bus, 0, NULL, 1) == -EINVAL);
  assert(bcmf_sdio_read32(&bus, 1, (uint32_t *)actual) == -EINVAL);
  assert(bcmf_sdio_read32(&bus, 0, NULL) == -EINVAL);
  assert(model.transfers == writes);
  assert(bcmf_sdio_bus_end(&bus) == 0);
  assert(!bus.active && !bus.window_valid);
  assert(model.selector[0] == 0x80 && model.selector[1] == 0x34 &&
         model.selector[2] == 0x12);
}

static void test_nvram_tail_blocks(void)
{
  struct bcmf_sdio_bus_s bus = { 0 };
  uint8_t data[1728];
  uint8_t actual[1728];

  seed();
  model.block_size = 64;
  model.reject_unaligned_byte = 1;
  memset(data, 0x5a, sizeof(data));
  assert(bcmf_sdio_bus_begin(&bus, &host) == 0);
  /* Pi4B NVRAM starts four bytes below a 64-byte boundary because the
   * final RAM word is reserved for its length token. Block-mode address
   * alignment is four bytes, not the FBR block size.
   */
  assert(bcmf_sdio_write_memory(&bus, 0x25f93c, data, sizeof(data)) == 0);
  assert(bus.bytes_done == sizeof(data) && model.transfers == 4);
  assert(bcmf_sdio_read_memory(&bus, 0x25f93c, actual, sizeof(actual)) == 0);
  assert(memcmp(data, actual, sizeof(data)) == 0);
  assert(bcmf_sdio_bus_end(&bus) == 0);
}

static void test_recovery(void)
{
  struct bcmf_sdio_bus_s bus = { 0 };
  uint8_t data[1024] = { 0 };
  unsigned int writes;
  unsigned int i;

  for (i = 1; i <= 5; i++)
    {
      seed();
      memset(&bus, 0, sizeof(bus));
      model.fail_byte_read = i;
      assert(bcmf_sdio_bus_begin(&bus, &host) == -ETIMEDOUT);
      assert(!bus.active && model.byte_writes == 0);
    }

  for (i = 1; i <= 3; i++)
    {
      seed();
      memset(&bus, 0, sizeof(bus));
      assert(bcmf_sdio_bus_begin(&bus, &host) == 0);
      model.fail_byte_write = i;
      assert(bcmf_sdio_read_memory(&bus, 0x198000, data, 4) == -EIO);
      assert(model.transfers == 0 && !bus.window_valid);
      writes = model.byte_writes;
      assert(bcmf_sdio_read_memory(&bus, 0x198000, data, 4) == 0);
      assert(model.byte_writes == writes + 3);
      assert(bcmf_sdio_bus_end(&bus) == 0);
    }

  seed();
  memset(&bus, 0, sizeof(bus));
  assert(bcmf_sdio_bus_begin(&bus, &host) == 0);
  model.bad_selector = 2;
  assert(bcmf_sdio_read_memory(&bus, 0x198000, data, 4) == -EIO);
  assert(model.transfers == 0 && !bus.window_valid);
  model.bad_selector = 0;
  model.fail_transfer = 2;
  model.transfer_flags = 1;
  assert(bcmf_sdio_read_memory(&bus, 0x19fe00, data, sizeof(data)) == -EIO);
  assert(bus.bytes_done == 512 && bus.last_flags == 1 && !bus.window_valid);
  assert(bcmf_sdio_write_memory(&bus, 0x19fe00, data, sizeof(data)) == 0);
  model.fail_transfer = model.transfers + 1;
  model.transfer_flags = 0;
  assert(bcmf_sdio_read_memory(&bus, 0x198000, data, 4) == -ETIMEDOUT);
  assert(bus.bytes_done == 0 && !bus.window_valid);
  model.fail_byte_write = model.byte_writes + 1;
  writes = model.byte_writes;
  assert(bcmf_sdio_bus_end(&bus) == -EUCLEAN);
  assert(bus.active && model.byte_writes == writes + 3);
  assert(bcmf_sdio_bus_end(&bus) == 0);
}

static void test_block_sizes(void)
{
  struct bcmf_sdio_bus_s bus;
  uint8_t data[1024];
  uint8_t actual[1024];
  unsigned int i;
  unsigned int size;

  memset(data, 0xa5, sizeof(data));
  for (i = 0; i < 4; i++)
    {
      seed();
      memset(&bus, 0, sizeof(bus));
      size = i == 0 ? 0 : i == 1 ? 1 : i == 2 ? 64 : 512;
      model.block_size = size;
      assert(bcmf_sdio_bus_begin(&bus, &host) == 0);
      assert(bus.block_size == size);
      assert(bcmf_sdio_write_memory(&bus, 0x198000, data, 1023) == 0);
      assert(model.ram[1022] == 0xa5 && model.ram[1023] == 0);
      assert(bcmf_sdio_read_memory(&bus, 0x198000, actual, 1023) == 0);
      assert(memcmp(data, actual, 1023) == 0);
      assert(bcmf_sdio_bus_end(&bus) == 0);
    }

  seed();
  memset(&bus, 0, sizeof(bus));
  model.block_size = 1024;
  assert(bcmf_sdio_bus_begin(&bus, &host) == -ENOTSUP);
  assert(!bus.active && model.byte_writes == 0 && model.transfers == 0);
}

static void test_chip(void)
{
  struct bcmf_sdio_bus_s bus = { 0 };
  struct bcmf43455_chip_s chip;
  uint32_t value = 0;

  seed();
  assert(bcmf_sdio_bus_begin(&bus, &host) == 0);
  assert(bcmf_sdio_read32(&bus, 0x18000000, &value) == 0);
  assert(value == 0x15264345 && model.register_writes == 0);
  assert(bcmf43455_probe(&bus, &chip) == 0);
  assert(chip.identified && !chip.touched);
  assert(bcmf43455_prepare(&bus, &chip) == 0);
  assert(chip.passive && chip.touched && chip.ram_size == 819200);
  assert(chip.ram_base == 0x198000 && model.bank == 3);
  assert(model.ioctl == 0x21 && model.reset == 0);
  assert(bcmf43455_prepare(&bus, &chip) == -EINVAL);
  assert(bcmf43455_hold_reset(&bus, &chip) == 0);
  assert(!chip.passive && model.reset == 1);
  assert(bcmf43455_restore(&bus, &chip) == 0);
  assert(model.ioctl == chip.ioctl_before && model.reset == chip.reset_before);
  assert(bcmf_sdio_bus_end(&bus) == 0);

  seed();
  memset(&bus, 0, sizeof(bus));
  model.ioctl = 0x21;
  model.reset = 0;
  assert(bcmf_sdio_bus_begin(&bus, &host) == 0);
  assert(bcmf43455_probe(&bus, &chip) == 0);
  assert(bcmf43455_prepare(&bus, &chip) == 0);
  assert(bcmf43455_restore(&bus, &chip) == 0);
  assert(model.ioctl == 0x21 && model.reset == 0);
  assert(bcmf_sdio_bus_end(&bus) == 0);
}

static void test_chip_errors(void)
{
  struct bcmf_sdio_bus_s bus;
  struct bcmf43455_chip_s chip;
  unsigned int i;

  for (i = 0; i < 4; i++)
    {
      seed();
      memset(&bus, 0, sizeof(bus));
      assert(bcmf_sdio_bus_begin(&bus, &host) == 0);
      model.chip = i == 0 ? 0xffffffff : i == 1 ? 0x15254345 :
                   i == 2 ? 0x25264345 : 0x15264344;
      assert(bcmf43455_probe(&bus, &chip) == -ENODEV);
      assert(!chip.identified && model.register_writes == 0);
      assert(bcmf43455_prepare(&bus, &chip) == -EINVAL);
      assert(bcmf_sdio_bus_end(&bus) == 0);
    }

  for (i = 0; i < 3; i++)
    {
      seed();
      memset(&bus, 0, sizeof(bus));
      assert(bcmf_sdio_bus_begin(&bus, &host) == 0);
      assert(bcmf43455_probe(&bus, &chip) == 0);
      if (i == 0)
        {
          model.ignore_reset = 1;
        }
      else if (i == 1)
        {
          model.cap = 0;
        }
      else
        {
          model.bad_geometry = 1;
        }

      assert(bcmf43455_prepare(&bus, &chip) == (i == 0 ? -EIO : -EPROTO));
      assert(chip.touched && !chip.passive && model.bank == 3);
      model.ignore_reset = 0;
      assert(bcmf43455_hold_reset(&bus, &chip) == 0);
      assert(bcmf_sdio_bus_end(&bus) == 0);
    }

  seed();
  memset(&bus, 0, sizeof(bus));
  assert(bcmf_sdio_bus_begin(&bus, &host) == 0);
  assert(bcmf43455_probe(&bus, &chip) == 0);
  model.fail_register_write = 10; /* Saved bank-index restoration. */
  assert(bcmf43455_prepare(&bus, &chip) == -EUCLEAN);
  assert(!chip.passive && chip.touched);
  assert(bcmf43455_hold_reset(&bus, &chip) == 0);
  assert(bcmf_sdio_bus_end(&bus) == 0);
}

static void test_activation(void)
{
  struct bcmf_sdio_bus_s bus = { 0 };
  struct bcmf43455_chip_s chip;
  uint8_t vector[4] = { 0x98, 0xf1, 0x3e, 0xb8 };

  seed();
  model.intstatus = 0xf0;
  assert(bcmf_sdio_bus_begin(&bus, &host) == 0);
  assert(bcmf43455_probe(&bus, &chip) == 0);
  assert(bcmf43455_prepare(&bus, &chip) == 0);
  assert(bcmf43455_start(&bus, &chip, vector) == 0);
  assert(memcmp(model.vector, vector, 4) == 0);
  assert(model.ioctl == 1 && model.reset == 0 && model.intstatus == 0);
  assert(!chip.passive);
  assert(bcmf43455_restore(&bus, &chip) == 0);
  assert(bcmf_sdio_bus_end(&bus) == 0);
}

int main(void)
{
  struct bcmf_sdio_bus_s bus = { 0 };

  seed();
  assert(bcmf_sdio_bus_begin(NULL, &host) == -EINVAL);
  assert(bcmf_sdio_bus_begin(&bus, NULL) == -EINVAL);
  assert(bcmf_sdio_bus_end(&bus) == -EINVAL);
  test_memory();
  test_nvram_tail_blocks();
  test_recovery();
  test_block_sizes();
  test_chip();
  test_chip_errors();
  test_activation();
  puts("BCMF SDIO backplane and BCM43455 core tests passed");
  return 0;
}
