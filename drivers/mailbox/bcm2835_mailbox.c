/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements. See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.
 * The ASF licenses this file to you under the Apache License, Version 2.0.
 *
 * Mailbox register and property protocol adapted from Apache NuttX
 * arch/arm64/src/bcm2711/bcm2711_mailbox.c at
 * 5f6ac1eac1b062e39b8a1ac3855ceef975f5fa38.
 */

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/cache.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "bcm2835_mailbox.h"

#define MBOX_READ             0x00u
#define MBOX_READ_STATUS      0x18u
#define MBOX_WRITE            0x20u
#define MBOX_WRITE_STATUS     0x38u
#define MBOX_FULL             (1u << 31)
#define MBOX_EMPTY            (1u << 30)
#define MBOX_PROPERTY_CHANNEL 8u
#define MBOX_POLL_US          10u
#define MBOX_TIMEOUT_US       1000000u
#define MBOX_RESPONSE_OK      0x80000000u
#define MBOX_GET_FIRMWARE     0x00000001u
#define MBOX_GET_TEMPERATURE  0x00030006u
#define MBOX_GET_CLOCK_RATE   0x00030002u

static mutex_t g_mailbox_lock = NXMUTEX_INITIALIZER;
static uint32_t g_mailbox_buffer[BCM2835_MAILBOX_BUFFER_SIZE / sizeof(uint32_t)]
  __attribute__((aligned(BCM2835_MAILBOX_BUFFER_SIZE)));
static int g_mailbox_quarantined;

uintptr_t bcm2835_mailbox_buffer_address(void)
{
  return (uintptr_t)g_mailbox_buffer;
}

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words)
{
  uintptr_t buffer = (uintptr_t)g_mailbox_buffer;
  size_t line_size;
  unsigned int elapsed;
  unsigned int word;
  unsigned int response_bytes;
  uint32_t status;
  int ret;
  int unlock_ret;

  if (base == 0 || (base & 3u) != 0 ||
      base > UINTPTR_MAX - MBOX_WRITE_STATUS || tag == 0 ||
      value == NULL || response_words == NULL ||
      value_words == 0 || value_words > BCM2835_MAILBOX_MAX_VALUE_WORDS ||
      bus_address == 0 || (bus_address & 15u) != 0 ||
      bus_address > UINT32_MAX - (BCM2835_MAILBOX_BUFFER_SIZE - 1u))
    {
      return -EINVAL;
    }

  line_size = up_get_dcache_linesize();
  if (line_size == 0 || line_size > BCM2835_MAILBOX_BUFFER_SIZE ||
      (line_size & (line_size - 1u)) != 0 ||
      (buffer & (line_size - 1u)) != 0)
    {
      return -ENOTSUP;
    }

  ret = nxmutex_lock(&g_mailbox_lock);
  if (ret < 0)
    {
      return ret;
    }

  if (g_mailbox_quarantined)
    {
      ret = -EBUSY;
      goto out;
    }

  status = getreg32(base + MBOX_READ_STATUS);
  if (status == UINT32_MAX)
    {
      ret = -EIO;
      goto out;
    }

  if ((status & MBOX_EMPTY) == 0)
    {
      ret = -EBUSY;
      goto out;
    }

  for (elapsed = 0; elapsed < MBOX_TIMEOUT_US; elapsed += MBOX_POLL_US)
    {
      status = getreg32(base + MBOX_WRITE_STATUS);
      if (status == UINT32_MAX)
        {
          ret = -EIO;
          goto out;
        }

      if ((status & MBOX_FULL) == 0)
        {
          break;
        }

      up_udelay(MBOX_POLL_US);
    }

  if (elapsed == MBOX_TIMEOUT_US)
    {
      ret = -ETIMEDOUT;
      goto out;
    }

  memset(g_mailbox_buffer, 0, sizeof(g_mailbox_buffer));
  g_mailbox_buffer[0] = (6u + value_words) * sizeof(uint32_t);
  g_mailbox_buffer[2] = tag;
  g_mailbox_buffer[3] = value_words * sizeof(uint32_t);
  g_mailbox_buffer[4] = value_words * sizeof(uint32_t);
  for (word = 0; word < value_words; word++)
    {
      g_mailbox_buffer[5 + word] = value[word];
    }

  up_flush_dcache(buffer, buffer + sizeof(g_mailbox_buffer));
  putreg32(bus_address | MBOX_PROPERTY_CHANNEL, base + MBOX_WRITE);

  ret = -ETIMEDOUT;
  for (elapsed = 0; elapsed < MBOX_TIMEOUT_US; elapsed += MBOX_POLL_US)
    {
      status = getreg32(base + MBOX_READ_STATUS);
      if (status == UINT32_MAX)
        {
          ret = -EIO;
          break;
        }

      if ((status & MBOX_EMPTY) == 0)
        {
          if (getreg32(base + MBOX_READ) !=
              (bus_address | MBOX_PROPERTY_CHANNEL))
            {
              ret = -EIO;
              break;
            }

          up_invalidate_dcache(buffer, buffer + sizeof(g_mailbox_buffer));
          response_bytes = g_mailbox_buffer[4] & ~MBOX_RESPONSE_OK;
          if (g_mailbox_buffer[0] ==
                (6u + value_words) * sizeof(uint32_t) &&
              g_mailbox_buffer[1] == MBOX_RESPONSE_OK &&
              g_mailbox_buffer[2] == tag &&
              g_mailbox_buffer[3] == value_words * sizeof(uint32_t) &&
              (g_mailbox_buffer[4] & MBOX_RESPONSE_OK) != 0 &&
              response_bytes <= value_words * sizeof(uint32_t) &&
              (response_bytes & (sizeof(uint32_t) - 1u)) == 0 &&
              g_mailbox_buffer[5 + value_words] == 0)
            {
              for (word = 0; word < value_words; word++)
                {
                  value[word] = g_mailbox_buffer[5 + word];
                }

              *response_words = response_bytes / sizeof(uint32_t);
              ret = 0;
            }
          else
            {
              ret = -EIO;
            }

          goto out;
        }

      up_udelay(MBOX_POLL_US);
    }

  g_mailbox_quarantined = 1;

out:
  unlock_ret = nxmutex_unlock(&g_mailbox_lock);
  if (ret == 0 && unlock_ret < 0)
    {
      ret = unlock_ret;
    }

  return ret;
}

int bcm2835_mailbox_firmware_revision(uintptr_t base, uint32_t bus_address,
                                      uint32_t *revision)
{
  uint32_t value = 0;
  unsigned int response_words;
  int ret;

  if (revision == NULL)
    {
      return -EINVAL;
    }

  ret = bcm2835_mailbox_property(base, bus_address, MBOX_GET_FIRMWARE,
                                 &value, 1, &response_words);
  if (ret == 0)
    {
      if (response_words != 1)
        {
          return -EIO;
        }

      *revision = value;
    }

  return ret;
}

int bcm2835_mailbox_temperature(uintptr_t base, uint32_t bus_address,
                                uint32_t *millidegrees)
{
  uint32_t value[2] = { 0, 0 };
  unsigned int response_words;
  int ret;

  if (millidegrees == NULL)
    {
      return -EINVAL;
    }

  ret = bcm2835_mailbox_property(base, bus_address, MBOX_GET_TEMPERATURE,
                                 value, 2, &response_words);
  if (ret == 0)
    {
      if (response_words != 2 || value[0] != 0)
        {
          return -EIO;
        }

      *millidegrees = value[1];
    }

  return ret;
}

int bcm2835_mailbox_clock_rate(uintptr_t base, uint32_t bus_address,
                              uint32_t clock_id, uint32_t *rate_hz)
{
  uint32_t value[2];
  unsigned int response_words;
  int ret;

  if (clock_id == 0 || rate_hz == NULL)
    {
      return -EINVAL;
    }

  value[0] = clock_id;
  value[1] = 0;
  ret = bcm2835_mailbox_property(base, bus_address, MBOX_GET_CLOCK_RATE,
                                 value, 2, &response_words);
  if (ret == 0)
    {
      if (response_words != 2 || value[0] != clock_id)
        {
          return -EIO;
        }

      if (value[1] == 0)
        {
          return -ENODEV;
        }

      *rate_hz = value[1];
    }

  return ret;
}
