/****************************************************************************
 * tests/mmc/test_sdhci_sdio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/mmc/sdhci_sdio.h"

struct fake_host_s
{
  uint32_t status;
  uint32_t present;
  uint32_t control1;
  uint32_t argument;
  uint32_t command;
  uint32_t response[4];
  uint32_t status_clear;
  unsigned int commands;
  unsigned int cmd5_calls;
  int fail_clock;
  uint32_t cccr[16];
  uint32_t cis[8];
  uint32_t fbr[8];
};

static struct fake_host_s fake;

static uint32_t fake_read(void *context, unsigned int offset)
{
  assert(context == &fake);
  switch (offset)
    {
    case 0x24:
      return fake.present;
    case 0x2c:
      return fake.control1;
    case 0x30:
      if (fake.fail_clock)
        {
          return 0x00010000u;
        }

      return fake.status;
    case 0x40:
      return (0x5bu << 24) | (0x32u << 8) | 0x02u;
    case 0xfc:
      return 0x00040002u;
    case 0x10:
    case 0x14:
    case 0x18:
    case 0x1c:
      return fake.response[(offset - 0x10) / 4];
    default:
      return 0;
    }
}

static void fake_write(void *context, unsigned int offset, uint32_t value)
{
  unsigned int command;
  uint32_t argument;

  assert(context == &fake);
  switch (offset)
    {
    case 0x2c:
      fake.control1 = value & ~(1u << 24);
      if ((fake.control1 & 1u) != 0)
        {
          fake.control1 |= 2u;
        }
      break;
    case 0x30:
      fake.status &= ~value;
      fake.status_clear = value;
      break;
    case 0x08:
      fake.argument = value;
      break;
    case 0x0c:
      fake.command = value;
      fake.commands++;
      command = (value >> 24) & 0x3fu;
      argument = fake.argument;
      memset(fake.response, 0, sizeof(fake.response));
      if (command == 5)
        {
          fake.cmd5_calls++;
          fake.response[0] = fake.cmd5_calls > 1 ?
                             0xc0000000u : 0xc0000000u;
        }
      else if (command == 3)
        {
          fake.response[0] = 0x12340000u;
        }
      else if (command == 52)
        {
          unsigned int function = (argument >> 28) & 7u;
          unsigned int address = (argument >> 9) & 0x1ffffu;
          uint32_t data = 0;
          if (function == 0 && address < 16)
            {
              data = fake.cccr[address];
            }
          else if (function == 0 && address >= 0x1000 &&
                   address < 0x1000 + 8)
            {
              data = fake.cis[address - 0x1000];
            }
          else if (function == 0 && address >= 0x100 &&
                   address < 0x108)
            {
              data = fake.fbr[address - 0x100];
            }

          fake.response[0] = data | 0x1000u;
          if ((argument & (1u << 31)) != 0)
            {
              fake.response[0] = (fake.argument & 0xffu) | 0x1000u;
            }
        }

      fake.status = 0x00000003u;
      break;
    case 0x28:
    case 0x34:
    case 0x38:
      break;
    default:
      assert(0);
    }
}

static void fake_delay(void *context, unsigned int microseconds)
{
  assert(context == &fake);
  (void)microseconds;
}

int main(void)
{
  struct sdhci_sdio_ops_s ops =
    {
      .read = fake_read,
      .write = fake_write,
      .delay_us = fake_delay,
      .context = &fake
    };
  struct sdhci_sdio_host_s host;
  struct sdhci_sdio_info_s info;
  uint8_t value;
  uint8_t flags;

  assert(sdhci_sdio_initialize(NULL, &ops, NULL, &info) == -EINVAL);
  assert(sdhci_sdio_initialize(&host, NULL, NULL, &info) == -EINVAL);
  assert(sdhci_sdio_initialize(&host, &ops, NULL, NULL) == -EINVAL);

  memset(&fake, 0, sizeof(fake));
  fake.cccr[0] = 0x02;
  fake.cccr[1] = 0x02;
  fake.cccr[7] = 0x00;
  fake.cccr[9] = 0x00;
  fake.cccr[10] = 0x10;
  fake.cccr[11] = 0x00;
  fake.cis[0] = 0x10;
  fake.cis[1] = 0x0a;
  fake.cis[2] = 0xff;
  fake.cis[3] = 0x01;
  fake.fbr[0] = 0x00;
  fake.fbr[1] = 0xff;
  fake.fbr[2] = 0x00;
  fake.fbr[3] = 0x00;
  assert(sdhci_sdio_initialize(&host, &ops, NULL, &info) == 0);
  assert(host.version == 0x00040002u);
  assert(host.capabilities == 0x5b003202u);
  assert(host.base_clock_hz == 50000000u);
  assert(info.ocr == 0xc0000000u);
  assert(info.function_count == 4);
  assert(info.rca == 0x12340000u);
  assert(info.cccr[0] == 2 && info.cccr[7] == 0);
  assert(info.cis_pointer == 0x1000u);
  assert(info.cis[0] == 0x10 && info.cis[1] == 0x0a);
  assert(info.fbr[1] == 0xffu);
  assert(fake.commands > 20);
  assert(fake.status_clear != 0);

  {
    struct sdhci_sdio_config_s config =
      {
        .capabilities = 0x01210000u,
        .base_clock_hz = 250000000u
      };

    fake.status = 0;
    fake.cmd5_calls = 0;
    fake.fail_clock = 0;
    assert(sdhci_sdio_initialize(&host, &ops, &config, &info) == 0);
    assert(host.capabilities == 0x01210000u);
    assert(host.base_clock_hz == 250000000u);
  }

  assert(sdhci_sdio_read_byte(NULL, 0, 0, &value, &flags) == -EINVAL);
  assert(sdhci_sdio_read_byte(&host, 0, 0x20000, &value, &flags) ==
         -EINVAL);
  assert(sdhci_sdio_write_byte(&host, 8, 0, 1, &flags) == -EINVAL);
  assert(sdhci_sdio_read_byte(&host, 0, 0, NULL, &flags) == -EINVAL);

  memset(&fake, 0, sizeof(fake));
  fake.cccr[0] = 0x32;
  assert(sdhci_sdio_read_byte(&host, 0, 0, &value, &flags) == 0);
  assert(value == 0x32 && flags == 0);

  memset(&fake, 0, sizeof(fake));
  fake.cccr[0] = 0x5a;
  fake.status = 0;
  assert(sdhci_sdio_read_byte(&host, 0, 0, &value, &flags) == 0);
  assert(value == 0x5a);

  memset(&fake, 0, sizeof(fake));
  assert(sdhci_sdio_read_byte(&host, 0, 0, &value, &flags) == 0);
  assert((flags & 0x08u) == 0);

  puts("SDHCI SDIO tests passed.");
  return 0;
}
