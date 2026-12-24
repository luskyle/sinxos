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
  uint32_t status_enable;
  uint32_t signals;
  uint32_t deferred;
  uint64_t now;
  unsigned int locked;
  unsigned int tokens;
  unsigned int waits;
  unsigned int notify_count;
  unsigned int function_notify_count;
  int notify_error;
  int function_notify_error;
  int wait_error;
  int defer_command;
  int stale_wakes;
  struct sdhci_sdio_host_s *irq_host;
  uint32_t present;
  uint32_t control1;
  uint32_t control0;
  int ignore_card_wide;
  int ignore_card_narrow;
  int ignore_host_wide;
  int ignore_card_irq;
  int ignore_signal_irq;
  int ignore_cccr_irq;
  int ignore_cccr_irq_write;
  unsigned int cccr_writes;
  int ignore_status_irq;
  int bad_wide_readback;
  uint32_t argument;
  uint32_t block;
  uint32_t command;
  uint32_t response[4];
  uint32_t status_clear;
  uint32_t r5_response;
  uint32_t command_error;
  uint32_t data_error;
  unsigned int commands;
  unsigned int cmd5_calls;
  unsigned int resets;
  int fail_clock;
  int stall_data;
  int reset_stuck;
  uint32_t cccr[16];
  uint32_t cis[8];
  uint32_t fbr[8];
  uint8_t read_data[2048];
  uint8_t write_data[2048];
  unsigned int data_block_size;
  unsigned int data_blocks;
  unsigned int data_block;
  unsigned int data_word;
  unsigned int data_mode;
  unsigned int data_active;
};

static struct fake_host_s fake;
static void seed_transfer(const uint8_t *data, size_t length);

static int fake_is_write(void)
{
  return (fake.argument & (1u << 31)) != 0;
}

static size_t fake_position(void)
{
  return (size_t)fake.data_block * fake.data_block_size +
         (size_t)fake.data_word * 4u;
}

static unsigned int fake_chunk(void)
{
  unsigned int consumed = fake.data_word * 4u;
  unsigned int remaining = fake.data_block_size - consumed;

  return remaining > 4 ? 4u : (unsigned int)remaining;
}

static int fake_word_complete(void)
{
  fake.data_word++;
  if (fake.data_word * 4u < fake.data_block_size)
    {
      return 0;
    }

  fake.data_word = 0;
  fake.data_block++;
  if (fake.data_block < fake.data_blocks)
    {
      fake.status |= fake_is_write() ? 0x10u : 0x20u;
      return 0;
    }

  fake.data_active = 0;
  return 1;
}

static uint32_t fake_read(void *context, unsigned int offset)
{
  assert(context == &fake);
  switch (offset)
    {
    case 0x24:
      return fake.present;
    case 0x28:
      return fake.control0;
    case 0x20:
      {
        uint32_t word = 0;
        unsigned int chunk;
        unsigned int i;
        size_t position = fake_position();

        assert(fake.data_active && !fake_is_write());
        chunk = fake_chunk();
        for (i = 0; i < chunk; i++)
          {
            word |= (uint32_t)fake.read_data[position + i]
                    << (i * 8u);
          }

        if (fake_word_complete())
          {
            fake.status |= 0x00000002u | fake.data_error;
            fake.present &= ~0x00000800u;
          }

        return word;
      }

    case 0x2c:
      return fake.control1;
    case 0x30:
      if (fake.fail_clock)
        {
          return 0x00010000u;
        }

      return fake.status;
    case 0x34:
      return fake.status_enable;
    case 0x38:
      return fake.signals;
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
    case 0x28:
      if (!fake.ignore_host_wide || (value & 2u) == 0)
        {
          fake.control0 = value;
        }
      break;
    case 0x2c:
      fake.control1 = value & 0x00ffffffu;
      if ((value & 0x07000000u) != 0)
        {
          if (fake.reset_stuck)
            {
              fake.control1 |= value & 0x07000000u;
            }
          else
            {
              fake.resets++;
              fake.status = 0;
              fake.present = 0;
              fake.data_active = 0;
            }
        }

      if ((fake.control1 & 1u) != 0)
        {
          fake.control1 |= 2u;
        }
      break;
    case 0x20:
      {
        unsigned int chunk;
        unsigned int i;
        size_t position = fake_position();

        assert(fake.data_active && fake_is_write());
        chunk = fake_chunk();
        for (i = 0; i < chunk; i++)
          {
            fake.write_data[position + i] =
              (uint8_t)(value >> (i * 8u));
          }

        if (fake_word_complete())
          {
            fake.status |= 0x00000002u | fake.data_error;
            fake.present &= ~0x00000400u;
          }
      }
      break;
    case 0x30:
      fake.status &= ~value;
      fake.status_clear = value;
      break;
    case 0x04:
      fake.block = value;
      fake.data_block_size = value & 0xffffu;
      fake.data_blocks = (value >> 16) & 0xffffu;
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
          fake.response[0] = fake.cmd5_calls == 1 ?
                             0xb0ffff00u :
                             0xb0000000u |
                             (fake.argument & 0x00ffff00u);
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
              if ((argument & (1u << 31)) != 0 &&
                  !(address == 7u &&
                    ((fake.ignore_card_wide && (argument & 3u) == 2u) ||
                     (fake.ignore_card_narrow && (argument & 3u) == 0u))) &&
                  !(address == 4u &&
                    (fake.ignore_cccr_irq ||
                     (fake.ignore_cccr_irq_write &&
                      (argument & 0xffu) == 0))))
                {
                  fake.cccr[address] = argument & 0xffu;
                  if (address == 4u)
                    {
                      fake.cccr_writes++;
                    }
                }

              data = fake.cccr[address];
              if (address == 7u && fake.bad_wide_readback &&
                  (data & 3u) == 2u)
                {
                  data = 0xffu;
                }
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
      else if (command == 53)
        {
          if (fake.r5_response == 0)
            {
              fake.r5_response = 0x00001000u;
            }

          fake.response[0] = fake.r5_response;
          fake.data_mode = value & 0xffffu;
          fake.data_block = 0;
          fake.data_word = 0;
          fake.data_active = 1;
          fake.status = 0x00000001u | fake.command_error;
          if (!fake.stall_data && fake.command_error == 0)
            {
              fake.present |= fake_is_write() ? 0x00000400u :
                                               0x00000800u;
              fake.status |= fake_is_write() ? 0x10u : 0x20u;
            }

        }
      if (command != 53)
        {
          fake.status = 0x00000003u;
        }

      if (fake.irq_host != NULL && fake.defer_command)
        {
          fake.deferred = fake.status;
          fake.status = 0;
        }
      else if (fake.irq_host != NULL && fake.signals != 0)
        {
          (void)sdhci_sdio_interrupt(fake.irq_host);
        }

      break;
    case 0x34:
      if (!fake.ignore_status_irq)
        {
          fake.status_enable = value;
        }
      break;
    case 0x38:
      fake.signals = value;
      if (fake.ignore_signal_irq)
        {
          fake.signals &= ~0x100u;
        }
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

static void reset_fake(void)
{
  memset(&fake, 0, sizeof(fake));
}

static unsigned long event_lock(void *context)
{
  unsigned long old = fake.locked;

  assert(context == &fake);
  fake.locked++;
  return old;
}

static void event_unlock(void *context, unsigned long flags)
{
  assert(context == &fake && fake.locked == flags + 1);
  fake.locked--;
}

static int event_notify(void *context)
{
  assert(context == &fake && fake.locked != 0);
  fake.notify_count++;
  if (fake.notify_error != 0)
    {
      return fake.notify_error;
    }

  fake.tokens++;
  assert(fake.tokens <= 1);
  return 0;
}

static int event_function_notify(void *context)
{
  assert(context == &fake && fake.locked != 0);
  fake.function_notify_count++;
  if (fake.function_notify_error != 0)
    {
      return fake.function_notify_error;
    }
  return 0;
}

static uint64_t event_time(void *context)
{
  assert(context == &fake);
  return fake.now;
}

static int event_wait(void *context, unsigned int timeout_us)
{
  assert(context == &fake && fake.locked == 0 && timeout_us > 0);
  fake.waits++;
  fake.now += timeout_us > 100u ? 100u : timeout_us;
  if (fake.wait_error != 0)
    {
      return fake.wait_error;
    }

  if (fake.stale_wakes)
    {
      return 0;
    }

  if (fake.deferred != 0)
    {
      fake.status |= fake.deferred;
      fake.deferred = 0;
      (void)sdhci_sdio_interrupt(fake.irq_host);
    }
  else if ((fake.status & fake.signals) != 0)
    {
      (void)sdhci_sdio_interrupt(fake.irq_host);
    }

  if (fake.tokens != 0)
    {
      fake.tokens--;
      return 0;
    }

  fake.now += timeout_us > 100u ? timeout_us - 100u : 0u;
  return -ETIMEDOUT;
}

static void test_irq(struct sdhci_sdio_host_s *host)
{
  struct sdhci_sdio_event_ops_s event =
    {
      .lock = event_lock,
      .unlock = event_unlock,
      .wait = event_wait,
      .notify = event_notify,
      .function_notify = event_function_notify,
      .time_us = event_time,
      .context = &fake
    };
  uint8_t expected[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
  uint8_t data[8];
  uint8_t flags;
  unsigned int i;

  reset_fake();
  fake.status_enable = 0x07ff0033u | 0x100u;
  assert(sdhci_sdio_enable_irq(NULL, &event) == -EINVAL);
  assert(sdhci_sdio_enable_irq(host, NULL) == -EINVAL);
  event.notify = NULL;
  assert(sdhci_sdio_enable_irq(host, &event) == -EINVAL);
  event.notify = event_notify;
  fake.signals = 1;
  assert(sdhci_sdio_enable_irq(host, &event) == -EBUSY);
  fake.signals = 0;
  fake.present = 1;
  assert(sdhci_sdio_enable_irq(host, &event) == -EBUSY);
  fake.present = 0;
  assert(sdhci_sdio_enable_irq(host, &event) == 0);
  assert(sdhci_sdio_enable_irq(host, &event) == -EBUSY);
  fake.irq_host = host;
  fake.defer_command = 1;

  /* Delayed command, simultaneous data-ready and command completion,
   * single/multiple blocks, status left pending between phases.
   */

  seed_transfer(expected, sizeof(expected));
  assert(sdhci_sdio_read_extended(host, 1, 0, data, 8, 4,
                                  true, &flags) == 0);
  assert(memcmp(data, expected, 8) == 0);
  assert(host->irq_count != 0 && host->irq_waits != 0);
  assert(fake.signals == 0 && fake.locked == 0);
  assert(sdhci_sdio_write_extended(host, 1, 0, expected, 8, 4,
                                   true, &flags) == 0);
  assert(memcmp(fake.write_data, expected, 8) == 0);

  /* Completing before the task waits must not lose events or accumulate
   * semaphore tokens across a long series of commands.
   */

  fake.defer_command = 0;
  for (i = 0; i < 2048; i++)
    {
      assert(sdhci_sdio_read_byte(host, 0, 0, data, &flags) == 0);
    }

  assert(fake.tokens <= 1);
  fake.status = 0x100u;
  fake.signals = 1;
  i = host->irq_count;
  assert(sdhci_sdio_interrupt(host) == 0);
  assert(host->irq_count == i && fake.status == 0x100u);
  fake.signals = 0;

  fake.defer_command = 1;
  fake.command_error = 1u << 16;
  assert(sdhci_sdio_read_extended(host, 1, 0, data, 4, 0,
                                  true, &flags) == -ETIMEDOUT);
  assert(fake.signals == 0 && fake.resets == 1);
  fake.command_error = 0;
  assert(sdhci_sdio_read_extended(host, 1, 0, data, 4, 0,
                                  true, &flags) == 0);

  fake.data_error = 1u << 21;
  assert(sdhci_sdio_read_extended(host, 1, 0, data, 4, 0,
                                  true, &flags) == -EIO);
  assert(fake.signals == 0 && fake.resets == 2);
  fake.data_error = 0;
  fake.stall_data = 1;
  fake.stale_wakes = 1;
  fake.now = UINT64_MAX - 100u;
  assert(sdhci_sdio_read_extended(host, 1, 0, data, 4, 0,
                                  true, &flags) == -ETIMEDOUT);
  assert(fake.signals == 0 && fake.resets == 3);
  fake.stale_wakes = 0;
  fake.stall_data = 0;
  fake.deferred = 0;
  fake.wait_error = -ECANCELED;
  assert(sdhci_sdio_read_extended(host, 1, 0, data, 4, 0,
                                  true, &flags) == -ECANCELED);
  assert(fake.signals == 0);
  fake.wait_error = 0;

  /* Fresh event transport after disabling; IRQ notify failure is sticky,
   * masks the source and prevents another command being submitted.
   */

  sdhci_sdio_disable_irq(host);
  assert(!host->irq_enabled && fake.signals == 0);
  fake.tokens = 0;
  fake.deferred = 0;
  fake.notify_error = -EOVERFLOW;
  assert(sdhci_sdio_enable_irq(host, &event) == 0);
  assert(sdhci_sdio_read_extended(host, 1, 0, data, 4, 0,
                                  true, &flags) == -EOVERFLOW);
  i = fake.commands;
  assert(sdhci_sdio_read_byte(host, 0, 0, data, &flags) == -EOVERFLOW);
  assert(fake.commands == i && fake.signals == 0);
  sdhci_sdio_disable_irq(host);
  assert(sdhci_sdio_interrupt(host) == 0);
  sdhci_sdio_disable_irq(NULL);

  reset_fake();
  fake.status_enable = 0x07ff0033u | 0x100u;
  assert(sdhci_sdio_enable_irq(host, &event) == 0);
  assert(sdhci_sdio_enable_function_irq(host, 2u) == 0);
  fake.signals = 0x100u;
  fake.status = 0x100u;
  assert(sdhci_sdio_interrupt(host) == 0);
  assert(host->card_irq_pending && host->card_irq_count == 1);
  assert(fake.signals == 0 && fake.status == 0x100u &&
         fake.tokens == 1u && host->irq_notified &&
         fake.function_notify_count == 1u);
  fake.tokens = 0;
  assert(sdhci_sdio_wait_function_irq(host, 1000u) == 0);
  fake.ignore_signal_irq = 1;
  assert(sdhci_sdio_function_irq_ack(host) == -EUCLEAN);
  assert(host->card_irq_pending && !host->irq_notified);
  fake.ignore_signal_irq = 0;
  assert(sdhci_sdio_function_irq_ack(host) == 0);
  assert(!host->card_irq_pending && host->irq_notified == false);
  assert((fake.signals & 0x100u) != 0 && fake.status == 0x100u);
  assert(sdhci_sdio_function_irq_ack(host) == -EINVAL);

  assert(sdhci_sdio_rearm_function_irq(host) == 0);
  assert(sdhci_sdio_rearm_function_irq(NULL) == -EINVAL);

  fake.tokens = 0;
  fake.deferred = 0;
  assert(sdhci_sdio_wait_function_irq(host, 1000u) == -ETIMEDOUT);
  assert((fake.signals & 0x100u) != 0);

  fake.wait_error = -ECANCELED;
  fake.tokens = 0;
  assert(sdhci_sdio_wait_function_irq(host, 1000u) == -ECANCELED);
  fake.wait_error = 0;
  assert((fake.signals & 0x100u) != 0);
  sdhci_sdio_disable_irq(host);
}

static void seed_transfer(const uint8_t *data, size_t length)
{
  assert(length <= sizeof(fake.read_data));
  memcpy(fake.read_data, data, length);
}

static void expect_r5_error(struct sdhci_sdio_host_s *host,
                            uint32_t error, int expected)
{
  uint8_t data = 0;
  uint8_t flags = 0xaa;

  reset_fake();
  fake.r5_response = 0x00001000u | error;
  assert(sdhci_sdio_read_extended(host, 0, 0, &data, 1, 0, false,
                                  &flags) == expected);
  assert(flags == (uint8_t)(error >> 8));
  assert(fake.resets == 1);
  assert(fake.status == 0);
  assert(host->last_data_stage == SDHCI_SDIO_STAGE_COMMAND);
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
  uint8_t data[512];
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
  assert(info.ocr == 0xb0ffff00u);
  assert(info.function_count == 3);
  assert(fake.cmd5_calls == 2);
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

  assert(sdhci_sdio_set_bus_width(NULL, 4u) == -EINVAL);
  assert(sdhci_sdio_set_bus_width(&host, 8u) == -EINVAL);
  memset(&fake, 0, sizeof(fake));
  fake.control0 = 0xf00u;
  fake.cccr[7] = 0x80u;
  assert(sdhci_sdio_set_bus_width(&host, 4u) == 0);
  assert(fake.control0 == 0xf02u && fake.cccr[7] == 0x82u);
  assert(sdhci_sdio_set_bus_width(&host, 4u) == 0);
  assert(sdhci_sdio_set_bus_width(&host, 1u) == 0);
  assert(fake.control0 == 0xf00u && fake.cccr[7] == 0x80u);
  fake.cccr[8] = 0x40u;
  assert(sdhci_sdio_set_bus_width(&host, 4u) == -ENOTSUP);
  fake.cccr[8] = 0xc0u;
  assert(sdhci_sdio_set_bus_width(&host, 4u) == 0);
  assert(sdhci_sdio_set_bus_width(&host, 1u) == 0);
  fake.control0 |= 2u;
  assert(sdhci_sdio_set_bus_width(&host, 4u) == -EUCLEAN);
  fake.control0 &= ~2u;
  fake.ignore_card_wide = 1;
  assert(sdhci_sdio_set_bus_width(&host, 4u) == -EIO);
  assert(fake.control0 == 0xf00u && fake.cccr[7] == 0x80u);
  fake.ignore_card_wide = 0;
  fake.ignore_host_wide = 1;
  assert(sdhci_sdio_set_bus_width(&host, 4u) == -EIO);
  assert(fake.control0 == 0xf00u && fake.cccr[7] == 0x80u);
  fake.ignore_host_wide = 0;
  fake.bad_wide_readback = 1;
  assert(sdhci_sdio_set_bus_width(&host, 4u) == -EIO);
  assert(fake.control0 == 0xf00u && fake.cccr[7] == 0x80u);
  fake.ignore_card_narrow = 1;
  assert(sdhci_sdio_set_bus_width(&host, 4u) == -EUCLEAN);
  assert(fake.control0 == 0xf00u && fake.cccr[7] == 0x82u);

  memset(&fake, 0, sizeof(fake));
  assert(sdhci_sdio_read_byte(&host, 0, 0, &value, &flags) == 0);
  assert((flags & 0x08u) == 0);

  flags = 0xa5;
  assert(sdhci_sdio_read_extended(NULL, 0, 0, data, 1, 0, false,
                                  &flags) == -EINVAL);
  assert(sdhci_sdio_read_extended(&host, 8, 0, data, 1, 0, false,
                                  &flags) == -EINVAL);
  assert(sdhci_sdio_read_extended(&host, 0, 0x20000, data, 1, 0, false,
                                  &flags) == -EINVAL);
  assert(sdhci_sdio_read_extended(&host, 0, 0, NULL, 1, 0, false,
                                  &flags) == -EINVAL);
  assert(sdhci_sdio_read_extended(&host, 0, 0, data, 0, 0, false,
                                  &flags) == -EINVAL);
  assert(sdhci_sdio_read_extended(&host, 0, 0, data, 513, 0, false,
                                  &flags) == -EINVAL);
  assert(sdhci_sdio_read_extended(&host, 0, 0, data, 16, 2048, false,
                                  &flags) == -ENOTSUP);
  assert(sdhci_sdio_read_extended(&host, 0, 0, data, 5, 2, false,
                                  &flags) == -EINVAL);
  assert(sdhci_sdio_read_extended(&host, 0, 0, data, 512, 1, false,
                                  &flags) == -EINVAL);
  assert(sdhci_sdio_write_extended(&host, 0, 0, NULL, 1, 0, false,
                                   &flags) == -EINVAL);
  assert(flags == 0xa5);

  for (value = 0; value < 16; value++)
    {
      data[value] = (uint8_t)(0x31u + value * 3u);
    }

  reset_fake();
  seed_transfer(data, 16);
  fake.r5_response = 0x00001000u;
  flags = 0xa5;
  memset(data, 0, 16);
  assert(sdhci_sdio_read_extended(&host, 1, 0x100, data, 16, 0, true,
                                  &flags) == 0);
  assert(flags == 0);
  assert(fake.argument == 0x14020010u);
  assert(fake.block == 0x00010010u);
  assert(fake.data_mode == 0x00000012u);
  assert(((fake.command >> 16) & 0xffu) == 0x3au);
  assert(host.last_data_stage == SDHCI_SDIO_STAGE_DONE);
  for (value = 0; value < 16; value++)
    {
      assert(data[value] == (uint8_t)(0x31u + value * 3u));
    }

  reset_fake();
  memset(data, 0, sizeof(data));
  assert(sdhci_sdio_read_extended(&host, 0, 0, data, sizeof(data), 0,
                                  false, &flags) == 0);
  assert(fake.argument == 0);
  assert(fake.block == 0x00010200u);

  {
    const uint8_t source[3] = { 0x11u, 0x82u, 0x03u };

    reset_fake();
    seed_transfer(source, sizeof(source));
    memset(data, 0, sizeof(source));
    assert(sdhci_sdio_read_extended(&host, 1, 0x100, data, 3, 0, false,
                                    &flags) == 0);
    assert(fake.argument == 0x10020003u);
    assert(fake.block == 0x00010003u);
    assert(fake.data_mode == 0x00000012u);
    assert(memcmp(data, source, sizeof(source)) == 0);
  }

  {
    const uint8_t source[6] = { 1, 2, 3, 4, 5, 6 };

    reset_fake();
    assert(sdhci_sdio_write_extended(&host, 0, 0x20, source,
                                     sizeof(source), 3, true,
                                     &flags) == 0);
    assert(flags == 0);
    assert(fake.argument == 0x8c004002u);
    assert(fake.block == 0x00020003u);
    assert(fake.data_mode == 0x00000022u);
    assert(memcmp(fake.write_data, source, sizeof(source)) == 0);
  }

  {
    const uint8_t pattern[8] = { 8, 7, 6, 5, 4, 3, 2, 1 };

    reset_fake();
    seed_transfer(pattern, sizeof(pattern));
    memset(data, 0, sizeof(pattern));
    assert(sdhci_sdio_read_extended(&host, 0, 0x80, data,
                                    sizeof(pattern), 4, true,
                                    &flags) == 0);
    assert(fake.argument == 0x0c010002u);
    assert(fake.block == 0x00020004u);
    assert(fake.data_mode == 0x00000032u);
    assert(memcmp(data, pattern, sizeof(pattern)) == 0);
  }

  expect_r5_error(&host, 0x00000200u, -EINVAL);
  expect_r5_error(&host, 0x00000100u, -ERANGE);
  expect_r5_error(&host, 0x00000800u, -EIO);

  reset_fake();
  fake.command_error = 0x00100000u;
  flags = 0xa5;
  assert(sdhci_sdio_read_extended(&host, 0, 0, data, 1, 0, false,
                                  &flags) == -ETIMEDOUT);
  assert(fake.resets == 1);
  assert(fake.status == 0);
  assert(flags == 0xa5);
  assert(host.last_data_stage == SDHCI_SDIO_STAGE_COMMAND);

  reset_fake();
  fake.command_error = 0x00100000u;
  fake.reset_stuck = 1;
  assert(sdhci_sdio_read_extended(&host, 0, 0, data, 1, 0, false,
                                  &flags) == -EUCLEAN);
  assert(fake.resets == 0);
  assert(host.last_data_stage == SDHCI_SDIO_STAGE_RECOVER);

  reset_fake();
  seed_transfer(data, 1);
  fake.data_error = 0x00200000u;
  assert(sdhci_sdio_read_extended(&host, 0, 0, data, 1, 0, false,
                                  &flags) == -EIO);
  assert(fake.resets == 1);
  assert(fake.status == 0);
  assert(host.last_data_stage == SDHCI_SDIO_STAGE_COMPLETE);

  reset_fake();
  fake.stall_data = 1;
  assert(sdhci_sdio_read_extended(&host, 0, 0, data, 1, 0, false,
                                  &flags) == -ETIMEDOUT);
  assert(fake.resets == 1);
  assert(host.last_data_stage == SDHCI_SDIO_STAGE_DATA);

  test_irq(&host);
  {
    uint8_t pending = 0;
    struct sdhci_sdio_event_ops_s function_event =
      {
        .lock = event_lock, .unlock = event_unlock, .wait = event_wait,
        .notify = event_notify, .time_us = event_time, .context = &fake
      };
    reset_fake();
    fake.status_enable = 0x07ff0033u;
    assert(sdhci_sdio_enable_irq(&host, &function_event) == 0);
    assert(sdhci_sdio_enable_function_irq(&host, 3u) == 0);
    assert(fake.cccr[4] == 0x09u && (fake.signals & 0x100u) != 0);
    assert((fake.status_enable & 0x100u) != 0);
    fake.cccr[5] = 0x08u;
    assert(sdhci_sdio_function_irq_pending(&host, &pending) == 0 &&
           pending == 0x08u);
    assert(sdhci_sdio_disable_function_irq(&host, 3u) == 0);
    assert(fake.cccr[4] == 0 && (fake.signals & 0x100u) == 0);
    assert((fake.status_enable & 0x100u) == 0);
    assert(sdhci_sdio_enable_function_irq(&host, 0) == -EINVAL);
    assert(sdhci_sdio_enable_function_irq(&host, 8) == -EINVAL);
    assert(sdhci_sdio_function_irq_pending(&host, NULL) == -EINVAL);
    fake.present = 1;
    assert(sdhci_sdio_enable_function_irq(&host, 2u) == -EINVAL);
    fake.present = 0;
    fake.cccr[4] = 0;
    fake.ignore_cccr_irq = 1;
    assert(sdhci_sdio_enable_function_irq(&host, 2u) == -EIO);
    assert(fake.cccr[4] == 0);
    fake.ignore_cccr_irq = 0;
    fake.cccr[4] = 0x01u;
    fake.cccr[5] = 0;
    fake.signals = 0x100u;
    fake.status_enable |= 0x100u;
    assert(sdhci_sdio_enable_function_irq(&host, 4u) == 0);
    assert(sdhci_sdio_enable_function_irq(&host, 2u) == 0);
    assert(sdhci_sdio_disable_function_irq(&host, 2u) == 0);
    assert(fake.cccr[4] == 0x11u && (fake.signals & 0x100u) != 0);
    assert(sdhci_sdio_disable_function_irq(&host, 4u) == 0);
    assert(fake.cccr[4] == 0x00u && (fake.signals & 0x100u) == 0);
    fake.cccr[4] = 0x11u;
    fake.signals = 0;
    fake.ignore_signal_irq = 1;
    assert(sdhci_sdio_enable_function_irq(&host, 2u) == -EIO);
    assert(fake.cccr[4] == 0x11u);
    fake.ignore_signal_irq = 0;
    sdhci_sdio_disable_irq(&host);
    {
      struct sdhci_sdio_event_ops_s cleanup_event =
        {
          .lock = event_lock, .unlock = event_unlock, .wait = event_wait,
          .notify = event_notify, .time_us = event_time, .context = &fake
        };
      reset_fake();
      fake.status_enable = 0x07ff0033u;
      assert(sdhci_sdio_enable_irq(&host, &cleanup_event) == 0);
      fake.cccr[4] = 0x11u;
      fake.signals = 0;
      assert(sdhci_sdio_enable_function_irq(&host, 2u) == 0);
      sdhci_sdio_disable_irq(&host);
      assert(fake.cccr[4] == 0 && (fake.signals & 0x100u) == 0);
      assert((fake.status_enable & 0x100u) == 0);
      assert(host.irq_error == 0);
    }
    {
      struct sdhci_sdio_event_ops_s cleanup_event =
        {
          .lock = event_lock, .unlock = event_unlock, .wait = event_wait,
          .notify = event_notify, .time_us = event_time, .context = &fake
        };
      reset_fake();
      fake.status_enable = 0x07ff0033u;
      assert(sdhci_sdio_enable_irq(&host, &cleanup_event) == 0);
      fake.cccr[4] = 0x11u;
      assert(sdhci_sdio_enable_function_irq(&host, 2u) == 0);
      fake.ignore_cccr_irq_write = 1;
      sdhci_sdio_disable_irq(&host);
      assert(host.irq_error < 0 && fake.signals == 0);
      fake.ignore_cccr_irq_write = 0;
    }
    {
      struct sdhci_sdio_event_ops_s close_event =
        {
          .lock = event_lock, .unlock = event_unlock, .wait = event_wait,
          .notify = event_notify, .time_us = event_time, .context = &fake
        };
      reset_fake();
      fake.status_enable = 0x07ff0033u;
      assert(sdhci_sdio_enable_irq(&host, &close_event) == 0);
      assert(sdhci_sdio_enable_function_irq(&host, 2u) == 0);
      fake.ignore_cccr_irq_write = 1;
      assert(sdhci_sdio_recover_close(&host) == -EIO && host.irq_enabled);
      fake.ignore_cccr_irq_write = 0;
      assert(sdhci_sdio_recover_close(&host) == 0 && !host.irq_enabled);
      assert(fake.cccr[4] == 0 && (fake.signals & 0x100u) == 0 &&
             (fake.status_enable & 0x100u) == 0);

      reset_fake();
      fake.status_enable = 0x07ff0033u;
      assert(sdhci_sdio_enable_irq(&host, &close_event) == 0);
      assert(sdhci_sdio_enable_function_irq(&host, 2u) == 0);
      fake.ignore_status_irq = 1;
      assert(sdhci_sdio_recover_close(&host) == -EIO && host.irq_enabled);
      fake.ignore_status_irq = 0;
      fake.status_enable &= ~0x100u;
      assert(sdhci_sdio_recover_close(&host) == 0 && !host.irq_enabled);
      assert(sdhci_sdio_recover_close(&host) == 0);
      assert(sdhci_sdio_recover_close(NULL) == -EINVAL);
    }
  }
  puts("SDHCI SDIO tests passed.");
  return 0;
}
