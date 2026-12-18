/****************************************************************************
 * drivers/i2c/bcm2711_bsc.c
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
 * FIFO helpers adapted from Apache NuttX bcm2711_i2c.c; fixed source and
 * integration differences are recorded in README.md.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_bsc.h"
#include "bcm2711_bsc_internal.h"

#define BSC_C        0x00u
#define BSC_S        0x04u
#define BSC_DLEN     0x08u
#define BSC_A        0x0cu
#define BSC_FIFO     0x10u
#define BSC_DIV      0x14u
#define BSC_DEL      0x18u
#define BSC_CLKT     0x1cu

#define C_READ      (1u << 0)
#define C_CLEAR     (1u << 4)
#define C_START     (1u << 7)
#define C_ENABLE    (1u << 15)
#define S_ACTIVE    (1u << 0)
#define S_DONE      (1u << 1)
#define S_TXW       (1u << 2)
#define S_TXD       (1u << 4)
#define S_RXD       (1u << 5)
#define S_TXE       (1u << 6)
#define S_NACK      (1u << 8)
#define S_CLOCK     (1u << 9)
#define S_EVENTS    (S_DONE | S_NACK | S_CLOCK)
#define FIFO_DEPTH  16u
#define CLEANUP_US  10000u

static const unsigned int g_offsets[] =
{
  BSC_C, BSC_DLEN, BSC_A, BSC_DIV, BSC_DEL, BSC_CLKT
};

struct deadline_s
{
  uint64_t start;
  unsigned int timeout;
  unsigned int remaining;
};

static bool valid(struct bcm2711_bsc_s *ctl)
{
  return ctl != NULL && ctl->identity == ctl;
}

static struct deadline_s deadline(struct bcm2711_bsc_s *ctl,
                                   unsigned int timeout)
{
  struct deadline_s result =
  {
    .start = ctl->ops.now_us(ctl->ops.context),
    .timeout = timeout,
    .remaining = ctl->poll_limit
  };
  return result;
}

static int step(struct bcm2711_bsc_s *ctl, struct deadline_s *limit)
{
  if (limit->remaining == 0 ||
      ctl->ops.now_us(ctl->ops.context) - limit->start >= limit->timeout)
    {
      return -ETIMEDOUT;
    }
  limit->remaining--;
  return 0;
}

static int read_reg(struct bcm2711_bsc_s *ctl, unsigned int offset,
                      uint32_t *value)
{
  return ctl->ops.read(ctl->ops.context, offset, value);
}

static int write_reg(struct bcm2711_bsc_s *ctl, unsigned int offset,
                       uint32_t value)
{
  int ret = ctl->ops.write(ctl->ops.context, offset, value);
  ctl->ops.barrier(ctl->ops.context);
  return ret;
}

static int write_checked(struct bcm2711_bsc_s *ctl, unsigned int offset,
                           uint32_t value)
{
  uint32_t actual;
  int ret = write_reg(ctl, offset, value);
  if (ret == 0)
    {
      ret = read_reg(ctl, offset, &actual);
      if (ret == 0 && actual != value)
        {
          ret = -EIO;
        }
    }
  return ret;
}

static int stopped(uint32_t status)
{
  return (status & (S_ACTIVE | S_RXD | S_EVENTS)) == 0 &&
         (status & S_TXE) != 0 ? 0 : -EBUSY;
}

static int status_error(uint32_t status)
{
  return (status & S_CLOCK) != 0 ? -ETIMEDOUT :
         (status & S_NACK) != 0 ? -EREMOTEIO :
         (status & (S_DONE | S_ACTIVE)) == (S_DONE | S_ACTIVE) ? -EIO : 0;
}

static int verify_original(struct bcm2711_bsc_s *ctl)
{
  uint32_t value;
  unsigned int i;
  int ret;
  for (i = 0; i < sizeof(g_offsets) / sizeof(g_offsets[0]); i++)
    {
      ret = read_reg(ctl, g_offsets[i], &value);
      if (ret < 0 || value != ctl->original[i])
        {
          return ret < 0 ? ret : -EUCLEAN;
        }
    }
  ret = read_reg(ctl, BSC_S, &value);
  return ret < 0 ? ret : stopped(value) == 0 ? 0 : -EUCLEAN;
}

static int cleanup(struct bcm2711_bsc_s *ctl)
{
  struct deadline_s limit = deadline(ctl, CLEANUP_US);
  uint32_t status;
  unsigned int i;
  int first;
  int ret;

  /* Keep the engine enabled while aborting an active read. Disabling it
   * with CLEAR can leave a NACK queued for a later transfer. No START is set.
   */
  first = write_reg(ctl, BSC_C, C_ENABLE | C_CLEAR |
                                (ctl->last_read ? C_READ : 0));
  for (;;)
    {
      ret = step(ctl, &limit);
      if (ret == 0)
        {
          ret = read_reg(ctl, BSC_S, &status);
        }
      if (ret < 0)
        {
          return ret;
        }
      if ((status & S_ACTIVE) == 0)
        {
          break;
        }
      ctl->ops.relax(ctl->ops.context);
    }

  ret = write_checked(ctl, BSC_C, 0);
  if (first == 0)
    {
      first = ret;
    }
  /* A failed disable is not permission to reconfigure a live controller. */
  if (ret < 0)
    {
      return ret;
    }
  ret = write_reg(ctl, BSC_S, S_EVENTS);
  if (first == 0)
    {
      first = ret;
    }
  for (i = 1; i < sizeof(g_offsets) / sizeof(g_offsets[0]); i++)
    {
      ret = write_checked(ctl, g_offsets[i], ctl->original[i]);
      if (first == 0)
        {
          first = ret;
        }
    }
  ret = verify_original(ctl);
  return first < 0 ? first : ret;
}

static int initialize(struct bcm2711_bsc_s *ctl,
                           const struct bcm2711_bsc_ops_s *ops,
                           uint32_t parent_hz, unsigned int poll_limit,
                           bool ceiling)
{
  uint32_t original[6];
  uint32_t status;
  unsigned int i;
  int ret;
  if (ctl == NULL || ops == NULL || ops->read == NULL || ops->write == NULL ||
      ops->barrier == NULL || ops->now_us == NULL || ops->relax == NULL ||
      ((ops->enter_transition == NULL) != (ops->leave_transition == NULL)) ||
      parent_hz == 0 || poll_limit == 0 || poll_limit > 10000000)
    {
      return -EINVAL;
    }
  if (ctl->identity != NULL)
    {
      return -EBUSY;
    }
  /* Do not publish a partially read snapshot. Initialization never writes. */
  for (i = 0; i < sizeof(g_offsets) / sizeof(g_offsets[0]); i++)
    {
      ret = ops->read(ops->context, g_offsets[i], &original[i]);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = ops->read(ops->context, BSC_S, &status);
  if (ret < 0)
    {
      return ret;
    }
  if (original[0] != 0 || stopped(status) < 0)
    {
      return -EBUSY;
    }
  if (original[1] > 65535 || original[2] > 127 ||
      original[3] > 65535 || original[5] > 65535)
    {
      return -ENOTSUP;
    }
  ctl->ops = *ops;
  memcpy(ctl->original, original, sizeof(original));
  ctl->parent_hz = parent_hz;
  ctl->poll_limit = poll_limit;
  ctl->active = false;
  ctl->fault = false;
  ctl->last_read = false;
  ctl->parent_is_ceiling = ceiling;
  ctl->identity = ctl;
  return 0;
}

int bcm2711_bsc_initialize(struct bcm2711_bsc_s *ctl,
                           const struct bcm2711_bsc_ops_s *ops,
                           uint32_t parent_hz, unsigned int poll_limit)
{
  return initialize(ctl, ops, parent_hz, poll_limit, false);
}

int bcm2711_bsc_initialize_ceiling(struct bcm2711_bsc_s *ctl,
                                   const struct bcm2711_bsc_ops_s *ops,
                                   uint32_t parent_ceiling_hz,
                                   unsigned int poll_limit)
{
  return initialize(ctl, ops, parent_ceiling_hz, poll_limit, true);
}

int bcm2711_bsc_uninitialize(struct bcm2711_bsc_s *ctl)
{
  int ret;
  if (!valid(ctl))
    {
      return -EINVAL;
    }
  if (ctl->active || ctl->fault)
    {
      return -EBUSY;
    }
  ret = verify_original(ctl);
  if (ret == 0)
    {
      memset(ctl, 0, sizeof(*ctl));
    }
  else
    {
      ctl->fault = true;
    }
  return ret;
}

static int fifo_transfer(struct bcm2711_bsc_s *ctl, bool reading,
                           uint8_t *buffer, size_t count, size_t *moved,
                           struct deadline_s *limit, uint32_t *status)
{
  size_t maximum = count < FIFO_DEPTH ? count : FIFO_DEPTH;
  uint32_t value;
  int ret = 0;
  *moved = 0;
  while (*moved < maximum)
    {
      ret = step(ctl, limit);
      if (ret == 0)
        {
          ret = read_reg(ctl, BSC_S, status);
        }
      if (ret < 0)
        {
          break;
        }
      if ((*status & (S_NACK | S_CLOCK)) != 0 ||
          (!reading && (*status & S_DONE) != 0) ||
          (*status & (reading ? S_RXD : S_TXD)) == 0)
        {
          break;
        }
      if (reading)
        {
          ret = read_reg(ctl, BSC_FIFO, &value);
          if (ret == 0)
            {
              buffer[*moved] = value & 0xff;
            }
        }
      else
        {
          ret = write_reg(ctl, BSC_FIFO, buffer[*moved]);
        }
      if (ret < 0)
        {
          break;
        }
      (*moved)++;
    }
  return ret;
}

static int prefix_status(struct bcm2711_bsc_s *ctl, struct deadline_s *limit,
                           uint32_t *status)
{
  int ret = step(ctl, limit);
  if (ret == 0)
    {
      ret = read_reg(ctl, BSC_S, status);
    }
  if (ret == 0)
    {
      ret = status_error(*status);
    }
  if (ret == 0 && (*status & S_DONE) != 0)
    {
      ret = -EIO; /* A STOP already occurred; never restart it as success. */
    }
  return ret;
}

/* Finish one write and queue the next request while TA is still asserted.
 * Start each prefix without preloading: TXW then identifies an active write
 * which still needs data, including after a preceding repeated START.
 * TXW is not asserted merely for a short FIFO if all bytes are already queued.
 */
static int send_prefix(struct bcm2711_bsc_s *ctl,
                         const struct bcm2711_bsc_message_s *msg,
                         const struct bcm2711_bsc_message_s *next,
                         struct deadline_s *limit, uint32_t *status,
                         size_t *prefix_bytes)
{
  size_t offset = 0;
  size_t moved;
  uintptr_t token;
  bool queued = false;
  int ret = 0;
  while (ret == 0 && !queued)
    {
      ret = prefix_status(ctl, limit, status);
      if (ret < 0)
        {
          break;
        }
      if ((*status & (S_ACTIVE | S_TXW)) != (S_ACTIVE | S_TXW))
        {
          ctl->ops.relax(ctl->ops.context);
          continue;
        }
      if (msg->length - offset > FIFO_DEPTH)
        {
          /* Retain a final batch for the short, nonpreemptible transition.
           * No FIFO wait or whole bus transaction runs with local IRQs masked.
           */
          ret = fifo_transfer(ctl, false, msg->buffer + offset,
                                msg->length - offset - FIFO_DEPTH, &moved,
                                limit, status);
          offset += moved;
          *prefix_bytes += moved;
          if (ret == 0)
            {
              ret = status_error(*status);
              ctl->ops.relax(ctl->ops.context);
            }
          continue;
        }

      token = ctl->ops.enter_transition(ctl->ops.context);
      ret = prefix_status(ctl, limit, status);
      if (ret == 0 &&
          (*status & (S_ACTIVE | S_TXW)) == (S_ACTIVE | S_TXW))
        {
          ret = fifo_transfer(ctl, false, msg->buffer + offset,
                                msg->length - offset, &moved, limit, status);
          offset += moved;
          *prefix_bytes += moved;
          if (ret == 0)
            {
              ret = status_error(*status);
            }
          if (ret == 0 && offset == msg->length)
            {
              ret = prefix_status(ctl, limit, status);
              if (ret == 0 && (*status & S_ACTIVE) == 0)
                {
                  ret = -EIO;
                }
              if (ret == 0)
                {
                  ret = write_checked(ctl, BSC_A, next->address);
                }
              if (ret == 0)
                {
                  /* DLEN reads count down while active; no fixed readback. */
                  ret = write_reg(ctl, BSC_DLEN, next->length);
                }
              if (ret == 0)
                {
                  ret = prefix_status(ctl, limit, status);
                  if (ret == 0 && (*status & S_ACTIVE) == 0)
                    {
                      ret = -EIO;
                    }
                }
              if (ret == 0)
                {
                  ctl->last_read = next->read;
                  ret = write_reg(ctl, BSC_C, C_ENABLE | C_START |
                                              (next->read ? C_READ : 0));
                }
              if (ret == 0)
                {
                  /* Do not clear DONE here. A STOP between the preceding
                   * check and START must remain visible and cause failure.
                   * Conservatively reject even an already-completed next
                   * message: it is indistinguishable from a missed Sr.
                   */
                  ret = prefix_status(ctl, limit, status);
                  if (ret == 0 && (*status & S_ACTIVE) == 0)
                    {
                      ret = -EIO;
                    }
                }
              queued = ret == 0;
            }
        }
      ctl->ops.leave_transition(ctl->ops.context, token);
      if (ret == 0 && !queued)
        {
          ctl->ops.relax(ctl->ops.context);
        }
    }
  return ret;
}

int bcm2711_bsc_validate(struct bcm2711_bsc_s *ctl,
                         const struct bcm2711_bsc_message_s *messages,
                         unsigned int count, uint32_t *divider)
{
  uint64_t calculated;
  unsigned int i;
  if (!valid(ctl) || messages == NULL || count == 0 || divider == NULL)
    {
      return -EINVAL;
    }
  if (count > BCM2711_BSC_MAX_MESSAGES)
    {
      return -E2BIG;
    }
  if (count > 1 && ctl->ops.enter_transition == NULL)
    {
      return -ENOTSUP;
    }
  for (i = 0; i < count; i++)
    {
      const struct bcm2711_bsc_message_s *msg = &messages[i];
      if (msg->address < 0x08 || msg->address > 0x77 || msg->buffer == NULL ||
          msg->length == 0 || msg->length > 65535 ||
          msg->frequency == 0 || msg->frequency > 400000)
        {
          return -EINVAL;
        }
      if ((i + 1 < count && msg->read) ||
          msg->frequency != messages[0].frequency)
        {
          return -ENOTSUP;
        }
    }
  calculated = ((uint64_t)ctl->parent_hz + messages[0].frequency - 1) /
               messages[0].frequency;
  calculated = (calculated + 1) & ~UINT64_C(1);
  /* Nonzero DEL samples must be strictly below DIV/2. */
  if (calculated < 4 || calculated > 65534)
    {
      return -ERANGE;
    }
  *divider = calculated;
  return 0;
}

int bcm2711_bsc_transfer(struct bcm2711_bsc_s *ctl,
                         const struct bcm2711_bsc_message_s *messages,
                         unsigned int count, unsigned int timeout_us,
                         struct bcm2711_bsc_result_s *result)
{
  const struct bcm2711_bsc_message_s *msg;
  struct deadline_s limit;
  uint32_t divider;
  uint32_t fedl;
  uint32_t redl;
  uint32_t status = 0;
  size_t moved;
  unsigned int i;
  int ret;
  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  if (!valid(ctl) || messages == NULL || count == 0 ||
      timeout_us == 0 || timeout_us > 1000000)
    {
      return result->error = -EINVAL;
    }
  if (ctl->active)
    {
      return result->error = -EBUSY;
    }
  if (ctl->fault)
    {
      return result->error = -EUCLEAN;
    }
  ret = bcm2711_bsc_validate(ctl, messages, count, &divider);
  if (ret < 0)
    {
      return result->error = ret;
    }
  msg = messages;
  fedl = divider / 16;
  redl = divider / 4;
  fedl = fedl == 0 ? 1 : fedl;
  redl = redl == 0 ? 1 : redl;
  result->frequency_is_ceiling = ctl->parent_is_ceiling;
  result->frequency_ceiling =
    ((uint64_t)ctl->parent_hz + divider - 1) / divider;
  result->actual_frequency = ctl->parent_is_ceiling ? 0 :
                             ctl->parent_hz / divider;
  ctl->active = true;
  ret = verify_original(ctl);
  if (ret < 0)
    {
      ctl->fault = true;
      ctl->active = false;
      return result->error = ret;
    }

  limit = deadline(ctl, timeout_us);
  ctl->last_read = msg->read;
  ret = write_reg(ctl, BSC_C, C_CLEAR);
  if (ret == 0)
    {
      ret = write_reg(ctl, BSC_S, S_EVENTS);
    }
  if (ret == 0)
    {
      ret = write_checked(ctl, BSC_DIV, divider);
    }
  if (ret == 0)
    {
      ret = write_checked(ctl, BSC_DEL, (fedl << 16) | redl);
    }
  if (ret == 0)
    {
      ret = write_checked(ctl, BSC_CLKT, 0);
    }
  if (ret == 0)
    {
      ret = write_checked(ctl, BSC_A, msg->address);
    }
  if (ret == 0)
    {
      ret = write_checked(ctl, BSC_DLEN, msg->length);
    }
  if (ret == 0 && count == 1 && !msg->read)
    {
      ret = fifo_transfer(ctl, false, msg->buffer, msg->length, &moved,
                            &limit, &status);
      result->bytes += moved;
      if (ret == 0)
        {
          ret = status_error(status);
        }
    }
  if (ret == 0)
    {
      ret = step(ctl, &limit);
    }
  if (ret == 0)
    {
      ret = write_reg(ctl, BSC_C, C_ENABLE | C_START |
                                  (msg->read ? C_READ : 0));
    }
  for (i = 0; ret == 0 && i + 1 < count; i++)
    {
      ret = send_prefix(ctl, &messages[i], &messages[i + 1], &limit, &status,
                          &result->prefix_bytes);
    }
  msg = &messages[count - 1];
  if (ret == 0 && count > 1 && !msg->read)
    {
      /* TXD may still describe free space in the preceding prefix's FIFO.
       * Wait for TXW: only the next write, still missing its payload, can
       * assert it once the preceding write was completely supplied.
       */
      for (;;)
        {
          ret = prefix_status(ctl, &limit, &status);
          if (ret < 0 ||
              (status & (S_ACTIVE | S_TXW)) == (S_ACTIVE | S_TXW))
            {
              break;
            }
          ctl->ops.relax(ctl->ops.context);
        }
    }
  while (ret == 0)
    {
      ret = step(ctl, &limit);
      if (ret == 0)
        {
          ret = read_reg(ctl, BSC_S, &status);
        }
      if (ret < 0)
        {
          break;
        }
      if ((status & S_CLOCK) != 0)
        {
          ret = -ETIMEDOUT;
        }
      else if ((status & S_NACK) != 0)
        {
          ret = -EREMOTEIO;
        }
      else if ((status & (S_DONE | S_ACTIVE)) == (S_DONE | S_ACTIVE))
        {
          ret = -EIO;
        }
      else if (msg->read && (status & S_RXD) != 0 &&
               result->bytes == msg->length)
        {
          ret = -EOVERFLOW;
        }
      else if (result->bytes < msg->length &&
               (msg->read || (status & S_DONE) == 0))
        {
          ret = fifo_transfer(ctl, msg->read, msg->buffer + result->bytes,
                                msg->length - result->bytes, &moved,
                                &limit, &status);
          result->bytes += moved;
          if (ret == 0)
            {
              ret = status_error(status);
            }
          if (ret == 0 && moved != 0)
            {
              /* Inspect a fresh status after draining a DONE receive tail. */
              continue;
            }
          if (ret == 0 && (status & S_DONE) != 0)
            {
              ret = -EIO;
            }
        }
      else if ((status & S_DONE) != 0)
        {
          ret = (status & S_ACTIVE) == 0 && result->bytes == msg->length &&
                (msg->read || (status & S_TXE) != 0) ? 0 : -EIO;
          break;
        }
      if (ret == 0)
        {
          ctl->ops.relax(ctl->ops.context);
        }
    }
  result->status = status;
  result->error = ret;
  result->cleanup_error = cleanup(ctl);
  result->restored = result->cleanup_error == 0;
  ctl->fault = !result->restored;
  ctl->active = false;
  return ctl->fault ? -EUCLEAN : ret;
}

int bcm2711_bsc_recover(struct bcm2711_bsc_s *ctl)
{
  int ret;
  if (!valid(ctl))
    {
      return -EINVAL;
    }
  if (ctl->active)
    {
      return -EBUSY;
    }
  ctl->active = true;
  ret = cleanup(ctl);
  ctl->fault = ret != 0;
  ctl->active = false;
  return ret;
}
