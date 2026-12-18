/****************************************************************************
 * drivers/spi/bcm2711_spi.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.  The
 * ASF licenses this file to you under the Apache License, Version 2.0 (the
 * "License"); you may not use this file except in compliance with the
 * License.  You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.  See the
 * License for the specific language governing permissions and limitations
 * under the License.
 *
 * FIFO byte helpers adapted from Apache NuttX bcm2711_spi.c; the pinned
 * source, register reference and integration differences are in README.md.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "bcm2711_spi_internal.h"

#define SPI_CS      0x00u
#define SPI_FIFO    0x04u
#define SPI_CLK     0x08u
#define CS_CLEAR    (3u << 4)
#define CS_TA       (1u << 7)
#define CS_DONE     (1u << 16)
#define CS_RXD      (1u << 17)
#define CS_TXD      (1u << 18)
#define CS_RO       (0x1fu << 16)
#define CS_IDLE     0x0fu
#define CLEANUP_US  10000u

static const unsigned int g_offsets[] = { SPI_CS, SPI_CLK, 0x0c, 0x10, 0x14 };

struct deadline_s
{
  uint64_t start;
  uint64_t last;
  unsigned int timeout;
  unsigned int remaining;
};

static int normal(int ret) { return ret > 0 ? -EIO : ret; }
static bool valid(struct bcm2711_spi_s *ctl)
{ return ctl != NULL && ctl->identity == ctl; }

static struct deadline_s deadline(struct bcm2711_spi_s *ctl, unsigned int us)
{
  uint64_t now = ctl->ops.now_us(ctl->ops.context);
  return (struct deadline_s){now, now, us, ctl->poll_limit};
}

static int step(struct bcm2711_spi_s *ctl, struct deadline_s *limit)
{
  uint64_t now = ctl->ops.now_us(ctl->ops.context);
  if (now < limit->last) { return -EIO; }
  limit->last = now;
  if (!limit->remaining || now - limit->start >= limit->timeout)
    { return -ETIMEDOUT; }
  limit->remaining--;
  return 0;
}

static int read_reg(struct bcm2711_spi_s *ctl, struct deadline_s *limit,
                    unsigned int offset, uint32_t *value)
{
  int ret = step(ctl, limit);
  if (ret == 0) { ret = normal(ctl->ops.read(ctl->ops.context, offset, value)); }
  if (ret == 0) { ret = step(ctl, limit); }
  return ret;
}

static int write_reg(struct bcm2711_spi_s *ctl, struct deadline_s *limit,
                     unsigned int offset, uint32_t value)
{
  int ret = step(ctl, limit);
  if (ret == 0)
    {
      ret = normal(ctl->ops.write(ctl->ops.context, offset, value));
      ctl->ops.barrier(ctl->ops.context);
    }
  if (ret == 0) { ret = step(ctl, limit); }
  return ret;
}

static int snapshot(struct bcm2711_spi_s *ctl, struct deadline_s *limit,
                    uint32_t words[5])
{
  for (unsigned int i = 0; i < 5; i++)
    {
      int ret = read_reg(ctl, limit, g_offsets[i], &words[i]);
      if (ret != 0) { return ret; }
    }
  /* Inactive normal SPI: TX has room; no RX, DONE, IRQ or alternate mode. */
  if ((words[0] & ~CS_IDLE) != CS_TXD ||
      (words[0] & 3u) > 1u || words[1] > 65535u ||
      words[2] > 65535u || words[3] > 15u) { return -EBUSY; }
  words[0] &= CS_IDLE;
  return 0;
}

static int restore(struct bcm2711_spi_s *ctl)
{
  struct deadline_s limit = deadline(ctl, CLEANUP_US);
  uint32_t status;
  /* Drop TA first. Do not change clocks or clear FIFOs until readback proves
   * TA, DMA and alternate modes are off. FIFO writes with TA=0 are forbidden:
   * they would program DLEN/CS rather than enqueue a byte.
   */
  int ret = write_reg(ctl, &limit, SPI_CS, ctl->original[0]);
  if (ret == 0) { ret = read_reg(ctl, &limit, SPI_CS, &status); }
  if (ret == 0 && (status & ~CS_RO) != ctl->original[0]) { ret = -EIO; }
  if (ret == 0)
    { ret = write_reg(ctl, &limit, SPI_CS, ctl->original[0] | CS_CLEAR); }
  for (unsigned int i = 1; i < 5 && ret == 0; i++)
    { ret = write_reg(ctl, &limit, g_offsets[i], ctl->original[i]); }
  uint32_t observed[5];
  if (ret == 0) { ret = snapshot(ctl, &limit, observed); }
  if (ret == 0 && memcmp(observed, ctl->original, sizeof(observed)))
    { ret = -EIO; }
  ctl->fault = ret != 0;
  return ret;
}

static int initialize(struct bcm2711_spi_s *ctl,
                           const struct bcm2711_spi_ops_s *ops,
                           uint32_t parent_hz, unsigned int poll_limit,
                           bool ceiling)
{
  if (ctl == NULL || ops == NULL || ops->read == NULL || ops->write == NULL ||
      ops->barrier == NULL || ops->now_us == NULL || ops->relax == NULL ||
      !parent_hz || poll_limit < 32u || poll_limit > 10000000u)
    { return -EINVAL; }
  if (ctl->identity != NULL) { return -EBUSY; }
  struct bcm2711_spi_s candidate = {.ops = *ops, .parent_hz = parent_hz,
                                    .poll_limit = poll_limit,
                                    .parent_is_ceiling = ceiling};
  struct deadline_s limit = deadline(&candidate, CLEANUP_US);
  int ret = snapshot(&candidate, &limit, candidate.original);
  if (ret != 0) { return ret; }
  *ctl = candidate;
  ctl->identity = ctl;
  return 0;
}

int bcm2711_spi_initialize(struct bcm2711_spi_s *ctl,
                           const struct bcm2711_spi_ops_s *ops,
                           uint32_t parent_hz, unsigned int poll_limit)
{
  return initialize(ctl, ops, parent_hz, poll_limit, false);
}

int bcm2711_spi_initialize_ceiling(struct bcm2711_spi_s *ctl,
                                   const struct bcm2711_spi_ops_s *ops,
                                   uint32_t parent_ceiling_hz,
                                   unsigned int poll_limit)
{
  return initialize(ctl, ops, parent_ceiling_hz, poll_limit, true);
}

int bcm2711_spi_uninitialize(struct bcm2711_spi_s *ctl)
{
  if (!valid(ctl)) { return -EINVAL; }
  if (ctl->active || ctl->fault) { return -EBUSY; }
  ctl->active = true;
  struct deadline_s limit = deadline(ctl, CLEANUP_US);
  uint32_t observed[5];
  int ret = snapshot(ctl, &limit, observed);
  if (ret == 0 && memcmp(observed, ctl->original, sizeof(observed)))
    { ret = -EUCLEAN; }
  ctl->active = false;
  if (ret == 0) { memset(ctl, 0, sizeof(*ctl)); }
  else { ctl->fault = true; }
  return ret;
}

int bcm2711_spi_validate(struct bcm2711_spi_s *ctl,
                    const struct bcm2711_spi_transfer_s *t, uint32_t *divider)
{
  if (!valid(ctl) || t == NULL || !t->length || t->length > 65535u ||
      !t->frequency || t->mode > 3u || t->chip_select > 1u) { return -EINVAL; }
  if (ctl->active) { return -EBUSY; }
  if (ctl->fault) { return -EUCLEAN; }
  uintptr_t tx = (uintptr_t)t->tx, rx = (uintptr_t)t->rx;
  if ((t->tx && tx > UINTPTR_MAX - t->length) ||
      (t->rx && rx > UINTPTR_MAX - t->length)) { return -EOVERFLOW; }
  if (t->tx && t->rx && tx != rx &&
      tx < rx + t->length && rx < tx + t->length) { return -EINVAL; }
  uint64_t d = ((uint64_t)ctl->parent_hz + t->frequency - 1u) / t->frequency;
  d = (d + 1u) & ~UINT64_C(1);
  if (d < 2u) { d = 2u; }
  if (d > 65536u) { return -ERANGE; }
  *divider = (uint32_t)d;
  return 0;
}

static int exchange(struct bcm2711_spi_s *ctl,
                    const struct bcm2711_spi_transfer_s *t,
                    struct bcm2711_spi_result_s *r,
                    struct deadline_s *limit, uint32_t control)
{
  for (;;)
    {
      uint32_t s, byte;
      int ret = read_reg(ctl, limit, SPI_CS, &s);
      if (ret != 0) { return ret; }
      r->status = s;
      if ((s & ~CS_RO) != (control | CS_TA)) { return -EIO; }
      if (r->rx_bytes == t->length && r->tx_bytes == t->length)
        {
          if (s & CS_RXD) { return -EOVERFLOW; }
          if (s & CS_DONE) { return 0; }
        }
      if (s & CS_RXD)
        {
          if (r->rx_bytes >= r->tx_bytes || r->rx_bytes >= t->length)
            { return -EPROTO; }
          ret = read_reg(ctl, limit, SPI_FIFO, &byte);
          if (ret != 0) { return ret; }
          if (t->rx) { t->rx[r->rx_bytes] = (uint8_t)byte; }
          r->rx_bytes++;
        }
      if (r->tx_bytes < t->length && (s & CS_TXD))
        {
          byte = t->tx ? t->tx[r->tx_bytes] : 0xffu;
          ret = write_reg(ctl, limit, SPI_FIFO, byte);
          if (ret != 0) { return ret; }
          r->tx_bytes++;
        }
      ctl->ops.relax(ctl->ops.context);
    }
}

int bcm2711_spi_transfer(struct bcm2711_spi_s *ctl,
                         const struct bcm2711_spi_transfer_s *t,
                         unsigned int timeout_us,
                         struct bcm2711_spi_result_s *result)
{
  uint32_t divider;
  int ret = bcm2711_spi_validate(ctl, t, &divider);
  if (ret != 0) { return ret; }
  if (result == NULL || !timeout_us || timeout_us > 1000000u) { return -EINVAL; }
  memset(result, 0, sizeof(*result));
  result->frequency_is_ceiling = ctl->parent_is_ceiling;
  result->actual_frequency = ctl->parent_is_ceiling ? 0 :
                            ctl->parent_hz / divider;
  result->frequency_ceiling = (uint32_t)(((uint64_t)ctl->parent_hz +
                                         divider - 1u) / divider);
  ctl->active = true;
  struct deadline_s limit = deadline(ctl, timeout_us);
  uint32_t observed[5];
  ret = snapshot(ctl, &limit, observed);
  if (ret == 0 && memcmp(observed, ctl->original, sizeof(observed)))
    { ret = -EUCLEAN; }
  if (ret != 0)
    {
      /* No write attempted: do not overwrite unexplained owner/state drift. */
      ctl->fault = true;
      ctl->active = false;
      result->error = ret;
      return ret;
    }
  uint32_t control = t->chip_select | (t->mode << 2);
  ret = write_reg(ctl, &limit, SPI_CLK, divider & 0xffffu);
  uint32_t check;
  if (ret == 0) { ret = read_reg(ctl, &limit, SPI_CLK, &check); }
  if (ret == 0 && check != (divider & 0xffffu)) { ret = -EIO; }
  if (ret == 0)
    { ret = write_reg(ctl, &limit, SPI_CS, control | CS_CLEAR | CS_TA); }
  if (ret == 0) { ret = exchange(ctl, t, result, &limit, control); }
  result->error = ret;
  result->cleanup_error = restore(ctl);
  result->restored = result->cleanup_error == 0;
  ctl->active = false;
  return result->restored ? ret : -EUCLEAN;
}

int bcm2711_spi_recover(struct bcm2711_spi_s *ctl)
{
  if (!valid(ctl)) { return -EINVAL; }
  if (ctl->active) { return -EBUSY; }
  ctl->active = true;
  int ret = restore(ctl);
  ctl->active = false;
  return ret == 0 ? 0 : -EUCLEAN;
}
