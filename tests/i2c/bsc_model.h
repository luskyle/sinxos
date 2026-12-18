/****************************************************************************
 * tests/i2c/bsc_model.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/i2c/bcm2711_bsc.h"

#define ENABLE (1u << 15)
#define START  (1u << 7)
#define CLEAR  (1u << 4)
#define READ   1u
#define TA     1u
#define DONE   2u
#define TXW    4u
#define TXD    (1u << 4)
#define RXD    (1u << 5)
#define TXE    (1u << 6)
#define NACK   (1u << 8)
#define CLOCK  (1u << 9)

struct model_s
{
  uint32_t registers[8];
  uint32_t original[8];
  uint8_t fifo[16];
  uint8_t source[256];
  uint8_t received[4096];
  unsigned int head;
  unsigned int count;
  unsigned int bus_bytes;
  unsigned int bus_length;
  unsigned int starts;
  unsigned int operations;
  unsigned int writes;
  unsigned int barriers;
  unsigned int fail_at;
  unsigned int event_at;
  unsigned int event_phase;
  unsigned int bus_rate;
  unsigned int byte_period;
  unsigned int byte_ticks;
  unsigned int tx_bytes;
  unsigned int phases;
  unsigned int repeated_starts;
  unsigned int stops;
  unsigned int transitions;
  unsigned int fifo_carries;
  unsigned int split_stage;
  unsigned int phase_address[BCM2711_BSC_MAX_MESSAGES];
  unsigned int phase_length[BCM2711_BSC_MAX_MESSAGES];
  bool phase_read[BCM2711_BSC_MAX_MESSAGES];
  uint32_t queued_length;
  uint32_t queued_address;
  uint32_t event;
  uint32_t events;
  uint64_t time;
  bool active;
  bool reading;
  bool hang;
  bool stuck_abort;
  bool freeze_clock;
  bool after;
  bool persistent;
  bool drop_write;
  bool short_read;
  bool extra_read;
  bool bad_done;
  bool abort_read_seen;
  bool critical;
  bool queued;
  bool queued_read;
};

static bool failure(struct model_s *m)
{
  m->operations++;
  return m->fail_at != 0 &&
         (m->operations == m->fail_at ||
          (m->persistent && m->operations >= m->fail_at));
}

static void phase_start(struct model_s *m, bool reading, unsigned int length,
                        unsigned int address)
{
  assert(length > 0 && length < 256 && m->phases < BCM2711_BSC_MAX_MESSAGES);
  m->reading = reading;
  m->active = true;
  m->bus_bytes = 0;
  m->bus_length = length;
  m->byte_ticks = 0;
  m->phase_address[m->phases] = address;
  m->phase_length[m->phases] = length;
  m->phase_read[m->phases++] = reading;
}

static void phase_end(struct model_s *m)
{
  if (m->queued)
    {
      /* An injected lost FIFO write or DLEN write can desynchronize stages.
       * Retain any FIFO residue instead of assuming it was magically flushed.
       * A successful transaction must still prove payload and phase lengths.
       */
      m->fifo_carries += m->count != 0;
      m->queued = false;
      m->repeated_starts++;
      phase_start(m, m->queued_read, m->queued_length, m->queued_address);
    }
  else
    {
      m->active = false;
      m->events |= DONE;
      m->stops++;
    }
}

static void tick(struct model_s *m)
{
  if (!m->active || m->hang)
    {
      return;
    }
  if (m->event != 0 && m->phases == m->event_phase + 1 &&
      m->bus_bytes >= m->event_at)
    {
      m->events |= m->event;
      m->active = false;
      return;
    }
  if ((!m->reading && m->count == 0) || (m->reading && m->count == 16))
    {
      return; /* Empty TX/full RX FIFO stretches the bus, not byte progress. */
    }
  if (++m->byte_ticks < m->byte_period)
    {
      return;
    }
  m->byte_ticks = 0;
  if (m->reading)
    {
      unsigned int length = m->bus_length - (m->short_read ? 1 : 0) +
                            (m->extra_read ? 1 : 0);
      if (m->count < 16 && m->bus_bytes < length)
        {
          m->fifo[(m->head + m->count) % 16] = m->source[m->bus_bytes++];
          m->count++;
        }
      if (m->bus_bytes == length)
        {
          phase_end(m);
        }
    }
  else if (m->count != 0)
    {
      assert(m->tx_bytes < sizeof(m->received));
      m->received[m->tx_bytes++] = m->fifo[m->head];
      m->bus_bytes++;
      m->head = (m->head + 1) % 16;
      m->count--;
      if (m->bus_bytes == m->bus_length)
        {
          phase_end(m);
        }
    }
}

static int model_read(void *context, unsigned int offset, uint32_t *value)
{
  struct model_s *m = context;
  bool fail = failure(m);
  assert(offset < BCM2711_BSC_SIZE && offset % 4 == 0 && value != NULL);
  if (fail && !m->after)
    {
      return -EIO;
    }
  if (offset == 4)
    {
      tick(m);
      *value = m->events | (m->active ? TA : 0) |
               (m->count < 16 ? TXD : 0) | (m->count == 0 ? TXE : 0) |
               (m->reading && m->count != 0 ? RXD : 0);
      if (m->active && !m->reading && m->count < 4 &&
          m->bus_bytes + m->count < m->bus_length)
        {
          *value |= TXW;
        }
      if (m->bad_done && m->active)
        {
          *value |= DONE;
        }
    }
  else if (offset == 0x10)
    {
      assert(m->reading && m->count > 0);
      *value = m->fifo[m->head];
      m->head = (m->head + 1) % 16;
      m->count--;
    }
  else if (offset == 8 && m->active)
    {
      /* DLEN is a down-counter while active, a stored value when stopped. */
      *value = m->bus_length - m->bus_bytes;
    }
  else
    {
      *value = m->registers[offset / 4];
    }
  return fail ? -EIO : 0;
}

static int model_write(void *context, unsigned int offset, uint32_t value)
{
  struct model_s *m = context;
  bool fail = failure(m);
  assert(offset < BCM2711_BSC_SIZE && offset % 4 == 0);
  m->writes++;
  if (fail && !m->after)
    {
      return -EIO;
    }
  if (!(fail && m->drop_write))
    {
      /* Model latency can let a fully supplied write finish before the next
       * request's A write, or between the final TA check and START write.
       * DONE is latched even if another standalone START is then issued.
       */
      if (m->critical && m->active && !m->queued &&
          ((m->split_stage == 1 && offset == 0x0c) ||
           (m->split_stage == 2 && offset == 0 && (value & START) != 0)))
        {
          while (m->active && m->count != 0)
            {
              tick(m);
            }
        }
      if (offset == 0)
        {
          assert((value & ((1u << 8) | (1u << 9) | (1u << 10))) == 0);
          if ((value & CLEAR) != 0)
            {
              m->queued = false;
              m->head = 0;
              m->count = 0;
              if (m->active)
                {
                  if (m->reading)
                    {
                      assert((value & (ENABLE | READ)) == (ENABLE | READ));
                      m->abort_read_seen = true;
                    }
                  if (!m->stuck_abort)
                    {
                      m->active = false;
                      m->events |= DONE;
                    }
                }
            }
          if ((value & START) != 0)
            {
              assert((value & ENABLE) != 0);
              if (m->active)
                {
                  assert(m->critical && !m->reading && !m->queued);
                  m->queued = true;
                  m->queued_read = (value & READ) != 0;
                  m->queued_length = m->registers[2];
                  m->queued_address = m->registers[3];
                }
              else
                {
                  m->phases = 0;
                  m->tx_bytes = 0;
                  phase_start(m, (value & READ) != 0, m->registers[2],
                               m->registers[3]);
                }
              m->bus_rate = 250000000 / m->registers[5];
              m->starts++;
            }
          m->registers[0] = value & ~(START | CLEAR);
        }
      else if (offset == 4)
        {
          assert((value & ~(DONE | NACK | CLOCK)) == 0); /* Exact W1C. */
          m->events &= ~value;
        }
      else if (offset == 0x10)
        {
          assert(m->count < 16 && (!m->active || !m->reading));
          m->fifo[(m->head + m->count) % 16] = value & 0xff;
          m->count++;
        }
      else
        {
          assert(!m->active || (m->critical && (offset == 8 || offset == 12)));
          m->registers[offset / 4] = value;
        }
    }
  return fail && !m->drop_write ? -EIO : 0;
}

static void model_barrier(void *context)
{
  struct model_s *m = context;
  m->barriers++;
}

static uint64_t model_now(void *context)
{
  struct model_s *m = context;
  if (!m->freeze_clock)
    {
      m->time++;
    }
  return m->time;
}

static void model_relax(void *context)
{
  struct model_s *m = context;
  assert(!m->critical); /* Never poll/yield with transition IRQ masking. */
  if (!m->freeze_clock)
    {
      m->time += 2;
    }
}

static uintptr_t model_enter(void *context)
{
  struct model_s *m = context;
  assert(!m->critical);
  m->critical = true;
  m->transitions++;
  return 42;
}

static void model_leave(void *context, uintptr_t token)
{
  struct model_s *m = context;
  assert(m->critical && token == 42);
  m->critical = false;
}

static struct bcm2711_bsc_ops_s model_ops(struct model_s *model)
{
  struct bcm2711_bsc_ops_s ops =
  {
    .read = model_read, .write = model_write, .barrier = model_barrier,
    .now_us = model_now, .relax = model_relax, .context = model,
    .enter_transition = model_enter, .leave_transition = model_leave
  };
  return ops;
}

static void model_initialize(struct model_s *model)
{
  unsigned int i;
  memset(model, 0, sizeof(*model));
  model->registers[2] = 9;
  model->registers[3] = 0x23;
  model->registers[5] = 1000;
  model->registers[6] = 0x00400008;
  model->registers[7] = 33;
  model->byte_period = 1;
  memcpy(model->original, model->registers, sizeof(model->original));
  for (i = 0; i < sizeof(model->source); i++)
    {
      model->source[i] = (i * 13 + 19) & 0xff;
    }
}
