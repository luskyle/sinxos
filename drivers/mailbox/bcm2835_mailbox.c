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
#include "sinxos/stdbool.h"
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
#define MBOX_TAG_CAPACITY      BCM2835_MAILBOX_TAG_CAPACITY

static mutex_t g_mailbox_lock = NXMUTEX_INITIALIZER;
static uint32_t g_mailbox_buffer[BCM2835_MAILBOX_BUFFER_SIZE / sizeof(uint32_t)]
  __attribute__((aligned(BCM2835_MAILBOX_BUFFER_SIZE)));
static int g_mailbox_quarantined;

uintptr_t bcm2835_mailbox_buffer_address(void)
{
  return (uintptr_t)g_mailbox_buffer;
}

static bool mbox_wraps(const void *p, size_t size)
{
  return (uintptr_t)p > UINTPTR_MAX - size;
}

static bool mbox_overlaps(const void *a, size_t asize,
                           const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static int mailbox_diagnostic_result(
  struct bcm2835_mailbox_diagnostic_s *diagnostic, int result)
{
  if (diagnostic != NULL)
    {
      diagnostic->last_error = result;
    }

  return result;
}

int bcm2835_mailbox_properties_detailed(
  uintptr_t base, uint32_t bus_address,
  struct bcm2835_mailbox_tag_s *tags, unsigned int count,
  struct bcm2835_mailbox_diagnostic_s *diagnostic)
{
  uintptr_t buffer = (uintptr_t)g_mailbox_buffer;
  size_t line_size;
  unsigned int elapsed;
  unsigned int word, total_words = 3; /* header two words plus terminator */
  unsigned int response_bytes;
  unsigned int offsets[MBOX_TAG_CAPACITY];
  uint32_t status;
  int ret;
  int unlock_ret;

  if (diagnostic != NULL)
    {
      memset(diagnostic, 0, sizeof(*diagnostic));
    }

  if (base == 0 || (base & 3u) != 0 ||
      base > UINTPTR_MAX - MBOX_WRITE_STATUS || tags == NULL || !count ||
      count > MBOX_TAG_CAPACITY || mbox_wraps(tags, count * sizeof(*tags)) ||
      bus_address == 0 || (bus_address & 15u) != 0 ||
      bus_address > UINT32_MAX - (BCM2835_MAILBOX_BUFFER_SIZE - 1u))
    {
      return mailbox_diagnostic_result(diagnostic, -EINVAL);
    }

  for (unsigned int i = 0; i < count; i++)
    {
      if (!tags[i].tag ||
          tags[i].value_words > BCM2835_MAILBOX_MAX_VALUE_WORDS ||
          (tags[i].value_words && (tags[i].value == NULL ||
            mbox_wraps(tags[i].value, tags[i].value_words * sizeof(uint32_t)))))
        {
          return mailbox_diagnostic_result(diagnostic, -EINVAL);
        }
      for (unsigned int j = 0; j < i; j++)
        {
          if (tags[i].tag == tags[j].tag)
            {
              return mailbox_diagnostic_result(diagnostic, -EINVAL);
            }
          if (tags[i].value_words && tags[j].value_words &&
              mbox_overlaps(tags[i].value,
                            tags[i].value_words * sizeof(uint32_t),
                            tags[j].value,
                            tags[j].value_words * sizeof(uint32_t)))
            {
              return mailbox_diagnostic_result(diagnostic, -EINVAL);
            }
        }
      if (tags[i].value_words &&
          mbox_overlaps(tags[i].value,
                        tags[i].value_words * sizeof(uint32_t),
                        tags, count * sizeof(*tags)))
        {
          return mailbox_diagnostic_result(diagnostic, -EINVAL);
        }
      total_words += 3u + tags[i].value_words;
      if (total_words > BCM2835_MAILBOX_BUFFER_SIZE / sizeof(uint32_t))
        {
          return mailbox_diagnostic_result(diagnostic, -E2BIG);
        }
    }

  line_size = up_get_dcache_linesize();
  if (line_size == 0 || line_size > BCM2835_MAILBOX_BUFFER_SIZE ||
      (line_size & (line_size - 1u)) != 0 ||
      (buffer & (line_size - 1u)) != 0)
    {
      return mailbox_diagnostic_result(diagnostic, -ENOTSUP);
    }

  ret = nxmutex_lock(&g_mailbox_lock);
  if (ret < 0)
    {
      return mailbox_diagnostic_result(diagnostic, ret);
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
  g_mailbox_buffer[0] = total_words * sizeof(uint32_t);
  g_mailbox_buffer[1] = 0;
  word = 2;
  for (unsigned int i = 0; i < count; i++)
    {
      offsets[i] = word + 3u;
      g_mailbox_buffer[word++] = tags[i].tag;
      g_mailbox_buffer[word++] = tags[i].value_words * sizeof(uint32_t);
      g_mailbox_buffer[word++] = tags[i].value_words * sizeof(uint32_t);
      for (unsigned int j = 0; j < tags[i].value_words; j++)
        {
          g_mailbox_buffer[word++] = tags[i].value[j];
        }
    }
  g_mailbox_buffer[word++] = 0;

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
          if (diagnostic != NULL)
            {
              diagnostic->response_received = true;
              diagnostic->tag_count = count;
              diagnostic->message_size = g_mailbox_buffer[0];
              diagnostic->response_status = g_mailbox_buffer[1];
              diagnostic->terminator =
                g_mailbox_buffer[total_words - 1u];
              for (unsigned int i = 0; i < count; i++)
                {
                  unsigned int header = offsets[i] - 3u;

                  diagnostic->tags[i].tag = g_mailbox_buffer[header];
                  diagnostic->tags[i].request_bytes =
                    g_mailbox_buffer[header + 1u];
                  diagnostic->tags[i].response_status =
                    g_mailbox_buffer[header + 2u];
                  diagnostic->tags[i].response_bytes =
                    g_mailbox_buffer[header + 2u] & ~MBOX_RESPONSE_OK;
                }
            }
          if (g_mailbox_buffer[0] ==
                total_words * sizeof(uint32_t) &&
              g_mailbox_buffer[1] == MBOX_RESPONSE_OK &&
              g_mailbox_buffer[total_words - 1u] == 0)
            {
              word = 2;
              for (unsigned int i = 0; i < count; i++)
                {
                  response_bytes = g_mailbox_buffer[word + 2] &
                                   ~MBOX_RESPONSE_OK;
                  if (g_mailbox_buffer[word] != tags[i].tag ||
                      g_mailbox_buffer[word + 1] !=
                        tags[i].value_words * sizeof(uint32_t) ||
                      ((g_mailbox_buffer[word + 2] & MBOX_RESPONSE_OK) == 0 &&
                       !(count == 1 && tags[0].value_words == 0 &&
                         response_bytes == 0)) ||
                      response_bytes > tags[i].value_words * sizeof(uint32_t) ||
                      (response_bytes & (sizeof(uint32_t) - 1u)) != 0)
                    {
                      ret = -EIO;
                      goto out;
                    }
                  word += 3u + tags[i].value_words;
                }
              if (word != total_words - 1u)
                {
                  ret = -EIO;
                  goto out;
                }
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

  if (ret == 0)
    {
      /* Do not publish even a valid response if releasing serialization
       * failed: the caller must treat the entire operation as uncertain.
       */
      for (unsigned int i = 0; i < count; i++)
        {
          unsigned int response_words =
            (g_mailbox_buffer[offsets[i] - 3u + 2] &
             ~MBOX_RESPONSE_OK) / sizeof(uint32_t);
          for (unsigned int j = 0; j < response_words; j++)
            {
              tags[i].value[j] = g_mailbox_buffer[offsets[i] + j];
            }
        }
      for (unsigned int i = 0; i < count; i++)
        {
          tags[i].response_words =
            (g_mailbox_buffer[offsets[i] - 3u + 2] &
             ~MBOX_RESPONSE_OK) / sizeof(uint32_t);
        }
    }

  return mailbox_diagnostic_result(diagnostic, ret);
}

int bcm2835_mailbox_properties(uintptr_t base, uint32_t bus_address,
                               struct bcm2835_mailbox_tag_s *tags,
                               unsigned int count)
{
  return bcm2835_mailbox_properties_detailed(base, bus_address, tags, count,
                                              NULL);
}

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words)
{
  if (!tag || value == NULL || response_words == NULL || !value_words ||
      value_words > BCM2835_MAILBOX_MAX_VALUE_WORDS ||
      mbox_wraps(value, value_words * sizeof(uint32_t)))
    {
      return -EINVAL;
    }
  struct bcm2835_mailbox_tag_s request =
    {.tag = tag, .value = value, .value_words = value_words,
     .response_words = 0};
  int ret = bcm2835_mailbox_properties(base, bus_address, &request, 1);
  if (ret == 0)
    {
      *response_words = request.response_words;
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
