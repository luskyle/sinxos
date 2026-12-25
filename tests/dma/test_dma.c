/****************************************************************************
 * tests/dma/test_dma.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/dma/bcm2835_dma.h"

#define BASE      0x100000u
#define SECOND    0x200000u
#define WINDOW    0x1000u
#define SECOND_WIN 0x800u

static uint32_t regs[WINDOW / 4];
static uint32_t second_regs[SECOND_WIN / 4];
static unsigned int flushes;
static unsigned int invalidates;
static unsigned int delays;
static unsigned int resets;
static int active_cs_reads;
static int error_mode;
static int auto_complete = 1;
static int manual_cs = 0;
static unsigned int locks;
static unsigned int wakes;
static int wait_result;
static int notify_result;
static int complete_on_wait;
static int complete_addr_zero;
static struct bcm2835_dma_channel_s *irq_channel;

static unsigned long event_lock(void *context)
{
  assert(context == (void *)&regs);
  locks++;
  return locks - 1;
}

static void event_unlock(void *context, unsigned long flags)
{
  assert(context == (void *)&regs);
  assert(flags + 1u == locks);
  locks--;
}

static int event_wait(void *context, unsigned int timeout_us)
{
  assert(context == (void *)&regs && timeout_us != 0);
  wakes++;
  if (complete_on_wait && irq_channel != NULL)
    {
      regs[0x00u / 4] = 1u << 2;
      regs[0x04u / 4] = complete_addr_zero ? 0u : 0x1234u;
      (void)bcm2835_dma_channel_interrupt(irq_channel);
    }
  return wait_result;
}

static int event_notify(void *context)
{
  assert(context == (void *)&regs);
  return notify_result;
}

static uint64_t event_time(void *context)
{
  assert(context == (void *)&regs);
  return (uint64_t)wakes * 10u;
}

static uint32_t *reg_ptr(unsigned long address)
{
  if (address >= BASE && address < BASE + WINDOW)
    {
      return &regs[(address - BASE) / 4];
    }

  if (address >= SECOND && address < SECOND + SECOND_WIN)
    {
      return &second_regs[(address - SECOND) / 4];
    }

  assert(0);
  return NULL;
}

uint32_t getreg32(unsigned long address)
{
  uint32_t *reg = reg_ptr(address);
  uint32_t value = *reg;

  if (address == BASE + 0x04u && error_mode == 1)
    {
      return UINT32_MAX;
    }

  if (address == BASE + 0x00u && error_mode == 2)
    {
      return UINT32_MAX;
    }

  if (address == BASE + 0x20u)
    {
      return 0x04000000u;
    }

  if (error_mode == 3 && address == BASE + 0x00u && value == 1u)
    {
      return 0x100u;
    }

  if (auto_complete && address == BASE + 0x00u && value == 1u)
    {
      if (active_cs_reads == 0)
        {
          *reg = 0x0eu;
          regs[0x04u / 4] = 0;
          return 0x0eu;
        }

      active_cs_reads--;
      if (active_cs_reads > 0)
        {
          return 1u;
        }

      *reg = 0x0eu;
      regs[0x04u / 4] = 0;
      return 0x0eu;
    }

  return value;
}

void putreg32(uint32_t value, unsigned long address)
{
  uint32_t *reg = reg_ptr(address);
  if (manual_cs && address == BASE + 0x00u)
    {
      if ((value & (1u << 2)) != 0)
        {
          *reg &= ~(1u << 2);
          if ((value & 1u) != 0)
            {
              *reg |= 1u;
            }
        }
      else
        {
          *reg = value;
        }
    }
  else
    {
      *reg = value;
    }
  if (address == BASE + 0x00u && (value & (1u << 31)) != 0)
    {
      resets++;
      *reg = 0;
    }
}

void up_udelay(unsigned int us)
{
  assert(us == 10u);
  delays++;
}

void up_mdelay(unsigned int us)
{
  (void)us;
}

void up_clean_dcache(uintptr_t start, uintptr_t end)
{
  (void)start;
  (void)end;
}

void up_invalidate_dcache(uintptr_t start, uintptr_t end)
{
  assert(end > start);
  invalidates++;
}

void up_flush_dcache(uintptr_t start, uintptr_t end)
{
  assert(end > start);
  flushes++;
}

int main(void)
{
  struct bcm2835_dma_channel_s channel;
  struct bcm2835_dma_cb_s cb __attribute__((aligned(32)));
  unsigned char source[256] __attribute__((aligned(64)));
  unsigned char destination[256] __attribute__((aligned(64)));
  bool idle = false;

  memset(&channel, 0, sizeof(channel));
  assert(bcm2835_dma_channel_initialize(NULL, BASE, WINDOW, 0, false) ==
         -EINVAL);
  assert(bcm2835_dma_channel_initialize(&channel, 0, WINDOW, 0, false) ==
         -EINVAL);
  assert(bcm2835_dma_channel_initialize(&channel, BASE + 1, WINDOW, 0,
                                        false) == -EINVAL);
  assert(bcm2835_dma_channel_initialize(&channel, BASE, 4, 0, false) ==
         -EINVAL);
  assert(bcm2835_dma_channel_initialize(&channel, BASE, WINDOW, 11,
                                        false) == -EINVAL);
  assert(bcm2835_dma_channel_initialize(&channel, SECOND, SECOND_WIN, 10,
                                        true) == -EINVAL);
  assert(bcm2835_dma_channel_initialize(&channel, SECOND, SECOND_WIN, 15,
                                        true) == -EINVAL);
  assert(bcm2835_dma_channel_initialize(&channel, BASE, WINDOW, 0,
                                        false) == 0);
  assert(channel.base == BASE && !channel.lite && channel.initialized);
  assert(bcm2835_dma_channel_is_idle(&channel, NULL) == -EINVAL);
  assert(bcm2835_dma_channel_is_idle(NULL, &idle) == -EINVAL);
  assert(bcm2835_dma_channel_is_idle(&channel, &idle) == 0 && idle);
  assert(bcm2835_dma_channel_reset(&channel) == 0);

  assert(bcm2835_dma_channel_initialize(&channel, SECOND, SECOND_WIN, 14,
                                        true) == 0);
  assert(channel.base == SECOND + 0x300u);
  assert(bcm2835_dma_channel_initialize(&channel, BASE, 0x24, 10, false) ==
         -ERANGE);

  assert(bcm2835_dma_channel_initialize(&channel, BASE, WINDOW, 0,
                                        false) == 0);
  memset(&cb, 0, sizeof(cb));
  memset(source, 0x5a, sizeof(source));
  memset(destination, 0, sizeof(destination));
  assert(bcm2835_dma_memcpy(NULL, destination, 0xc0000100,
                            source, 0xc0000200, 64, &cb, 0xc0000300,
                            1000) == -EINVAL);
  assert(bcm2835_dma_memcpy(&channel, NULL, 0xc0000100, source,
                            0xc0000200, 64, &cb, 0xc0000300, 1000) ==
         -EINVAL);
  assert(bcm2835_dma_memcpy(&channel, destination, 0, source, 0xc0000200,
                            64, &cb, 0xc0000300, 1000) == -EINVAL);
  assert(bcm2835_dma_memcpy(&channel, destination, 0xc0000100, source,
                            0xc0000200, 0, &cb, 0xc0000300, 1000) ==
         -EINVAL);
  assert(bcm2835_dma_memcpy(&channel, destination, 0xc0000100, source,
                            0xc0000200, 64, &cb, 0xc0000300, 0) == -EINVAL);
  assert(bcm2835_dma_memcpy(&channel, destination, 0xfffffff0u, source,
                            0xc0000200, 64, &cb, 0xc0000300, 1000) ==
         -EINVAL);
  assert(bcm2835_dma_memcpy(&channel, destination, 0xc0000100, source,
                            0xc0000200, 64, &cb, 0xc0000100, 1000) ==
         -EINVAL);
  assert(bcm2835_dma_memcpy(&channel, destination, 0xc0000100, source,
                            0xc0000200, 64, &cb, 0xc0000300, 1000) == 0);
  assert(cb.info == 0x119u && cb.source == 0xc0000200 &&
         cb.destination == 0xc0000100 && cb.length == 64 &&
         cb.next == 0 && cb.stride == 0);
  assert(flushes == 3 && invalidates == 1);
  assert(regs[0x00u / 4] == 0x5u && regs[0x04u / 4] == 0);

  {
    struct bcm2835_dma_cb_s chain[3];
    struct bcm2835_dma_segment_s segments[3] =
      {
        {destination, 0xc0000100, source, 0xc0000200, 32},
        {destination + 64, 0xc0000140, source + 64, 0xc0000240, 48},
        {destination + 128, 0xc0000180, source + 128, 0xc0000280, 16}
      };
    unsigned int before = flushes;
    unsigned int invalidations = invalidates;

    assert(bcm2835_dma_memcpy_sg(NULL, segments, 3, chain,
                                 0xc0000300, 1000) == -EINVAL);
    assert(bcm2835_dma_memcpy_sg(&channel, NULL, 3, chain,
                                 0xc0000300, 1000) == -EINVAL);
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 0, chain,
                                 0xc0000300, 1000) == -EINVAL);
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, NULL,
                                 0xc0000300, 1000) == -EINVAL);
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000301, 1000) == -EINVAL);
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 0) == -EINVAL);
    regs[0x04u / 4] = 0x1234u;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == -EBUSY);
    regs[0x04u / 4] = 0;
    segments[1].source_dma = 0;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == -EINVAL);
    segments[1].source_dma = 0xc0000240;
    segments[1].destination_dma = segments[0].source_dma;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == -EINVAL);
    segments[1].destination_dma = segments[0].destination_dma;
    segments[1].destination_dma = 0xc0000220;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == -EINVAL);
    segments[1].destination_dma = 0xc0000140;

    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == 0);
    assert(chain[0].info == 0x118u && chain[0].source == 0xc0000200 &&
           chain[0].destination == 0xc0000100 && chain[0].length == 32 &&
           chain[0].next == 0xc0000320u);
    assert(chain[1].info == 0x118u && chain[1].next == 0xc0000340u &&
           chain[1].length == 48);
    assert(chain[2].info == 0x119u && chain[2].next == 0);
    assert(flushes == before + 7u);
    assert(invalidates == invalidations + 3u);
    assert(regs[0x00u / 4] == 0x5u && regs[0x04u / 4] == 0);

    regs[0x00u / 4] = 0;
    regs[0x04u / 4] = 0;
    active_cs_reads = 100000;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 100) == -ETIMEDOUT);
    active_cs_reads = 0;

    segments[0].destination_dma = 0xc0000300;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == -EINVAL);
    segments[0].destination_dma = 0xc0000100;

    segments[2].destination_dma = segments[1].destination_dma;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == -EINVAL);
    segments[2].destination_dma = 0xc0000180;

    segments[2].source_dma = segments[0].destination_dma;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == -EINVAL);
    segments[2].source_dma = 0xc0000280;

    segments[2].destination_dma = 0xc0000300;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == -EINVAL);
    segments[2].destination_dma = 0xc0000180;

    memset(&channel, 0, sizeof(channel));
    assert(bcm2835_dma_channel_initialize(&channel, BASE, WINDOW, 0,
                                          false) == 0);
    segments[0].length = 0x1000u;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == -EINVAL);
    channel.lite = true;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == -EINVAL);
    channel.lite = false;
    segments[0].length = 32;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 0xffffffffu, chain,
                                 0xc0000300, 1000) == -EINVAL);

    memset(&channel, 0, sizeof(channel));
    assert(bcm2835_dma_channel_initialize(&channel, BASE, WINDOW, 0,
                                          false) == 0);
    regs[0x04u / 4] = 0x1234u;
    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == -EBUSY);
    regs[0x04u / 4] = 0;
  }

  regs[0x00u / 4] = 0;
  regs[0x04u / 4] = 0;
  error_mode = 3;
  {
    struct bcm2835_dma_cb_s chain[3];
    struct bcm2835_dma_segment_s segments[3] =
      {
        {destination, 0xc0000100, source, 0xc0000200, 32},
        {destination + 64, 0xc0000140, source + 64, 0xc0000240, 48},
        {destination + 128, 0xc0000180, source + 128, 0xc0000280, 16}
      };
    unsigned int before = resets;
    unsigned int invalidations = invalidates;

    assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                 0xc0000300, 1000) == -EIO);
    assert(resets > before && invalidates == invalidations);
  }
  error_mode = 0;

  regs[0x00u / 4] = 1u;
  regs[0x04u / 4] = 0;
  error_mode = 1;
  assert(bcm2835_dma_memcpy(&channel, destination, 0xc0000100, source,
                            0xc0000200, 64, &cb, 0xc0000300, 1000) ==
         -EIO);

  regs[0x00u / 4] = 0;
  regs[0x04u / 4] = 0;
  error_mode = 2;
  assert(bcm2835_dma_channel_reset(&channel) == -EIO);

  error_mode = 0;
  regs[0x00u / 4] = 0;
  regs[0x04u / 4] = 0x1234;
  assert(bcm2835_dma_channel_is_idle(&channel, &idle) == 0 && !idle);
  regs[0x00u / 4] = 0u;
  regs[0x04u / 4] = 0u;
  active_cs_reads = 100000;
  delays = 0;
  assert(bcm2835_dma_memcpy(&channel, destination, 0xc0000100, source,
                            0xc0000200, 64, &cb, 0xc0000300, 100) ==
         -ETIMEDOUT);
  assert(delays >= 10u);

  error_mode = 3;
  regs[0x00u / 4] = 0;
  regs[0x04u / 4] = 0;
  assert(bcm2835_dma_memcpy(&channel, destination, 0xc0000100, source,
                            0xc0000200, 64, &cb, 0xc0000300, 100) ==
         -EIO);
  error_mode = 0;

  regs[0x00u / 4] = 0;
  regs[0x04u / 4] = 0;
  error_mode = 0;
  active_cs_reads = 0;
  memset(&cb, 0, sizeof(cb));
  assert(bcm2835_dma_mem_to_peripheral(&channel, source, 0xc0000200,
                                       0xfe00701cu, 64u, 10u, &cb,
                                       0xc0000300, 1000u) == 0);
  assert(cb.info == 0x000a0149u && cb.source == 0xc0000200 &&
         cb.destination == 0xfe00701cu && cb.length == 64u &&
         cb.next == 0u && cb.stride == 0u);
  assert(bcm2835_dma_mem_to_peripheral(&channel, source, 0xc0000200,
                                       0xfe00701cu, 63u, 10u, &cb,
                                       0xc0000300, 1000u) == -EINVAL);
  assert(bcm2835_dma_mem_to_peripheral(&channel, source, 0xc0000200,
                                       0xfe00701cu, 64u, 32u, &cb,
                                       0xc0000300, 1000u) == -EINVAL);
  assert(bcm2835_dma_mem_to_peripheral(&channel, source, 0xc0000200,
                                       0xfe00701cu, 64u, 10u, &cb,
                                       0xc0000300, 0u) == -EINVAL);
  assert(bcm2835_dma_mem_to_peripheral(NULL, source, 0xc0000200,
                                       0xfe00701cu, 64u, 10u, &cb,
                                       0xc0000300, 1000u) == -EINVAL);

  {
    struct bcm2835_dma_event_ops_s event =
      {
        .lock = event_lock,
        .unlock = event_unlock,
        .wait = event_wait,
        .notify = event_notify,
        .time_us = event_time,
        .context = &regs
      };

    memset(&channel, 0, sizeof(channel));
    auto_complete = 0;
    manual_cs = 1;
    assert(bcm2835_dma_channel_initialize(&channel, BASE, WINDOW, 0,
                                          false) == 0);
    assert(bcm2835_dma_channel_enable_irq(NULL, &event) == -EINVAL);
    assert(bcm2835_dma_channel_enable_irq(&channel, NULL) == -EINVAL);
    event.notify = NULL;
    assert(bcm2835_dma_channel_enable_irq(&channel, &event) == -EINVAL);
    event.notify = event_notify;
    event.time_us = NULL;
    assert(bcm2835_dma_channel_enable_irq(&channel, &event) == -EINVAL);
    event.time_us = event_time;
    assert(bcm2835_dma_channel_enable_irq(&channel, &event) == 0);
    assert(bcm2835_dma_channel_enable_irq(&channel, &event) == -EINVAL);
    assert(bcm2835_dma_channel_interrupt(NULL) == -EINVAL);
    irq_channel = &channel;

    regs[0x00u / 4] = 0;
    assert(bcm2835_dma_channel_interrupt(&channel) == 0 &&
           channel.irq_count == 0);
    regs[0x00u / 4] = 1u << 2;
    regs[0x04u / 4] = 0;
    assert(bcm2835_dma_channel_interrupt(&channel) == 0 &&
           channel.irq_count == 1 && channel.irq_pending &&
           channel.irq_complete && (regs[0] & (1u << 2)) == 0);
    channel.irq_pending = false;
    channel.irq_complete = false;
    notify_result = -EIO;
    regs[0x00u / 4] = 1u << 2;
    regs[0x04u / 4] = 0;
    assert(bcm2835_dma_channel_interrupt(&channel) == -EIO &&
           channel.irq_count == 2 && channel.irq_error == -EIO);
    notify_result = 0;
    channel.irq_error = 0;
    channel.irq_pending = false;
    channel.irq_complete = false;
    regs[0x00u / 4] = 1u << 2;
    regs[0x04u / 4] = 0x1234u;
    assert(bcm2835_dma_channel_interrupt(&channel) == 0 &&
           channel.irq_pending && !channel.irq_complete);
    channel.irq_pending = false;
    channel.irq_complete = false;
    regs[0x00u / 4] = 0x100u;
    assert(bcm2835_dma_channel_interrupt(&channel) == 0 &&
           channel.irq_error == -EIO && channel.irq_pending &&
           !channel.irq_complete);
    channel.irq_error = 0;
    channel.irq_pending = false;
    channel.irq_complete = false;

    regs[0x00u / 4] = 0;
    regs[0x04u / 4] = 0;
    wait_result = -ECANCELED;
    complete_on_wait = 0;
    assert(bcm2835_dma_memcpy(&channel, destination, 0xc0000100, source,
                              0xc0000200, 64, &cb, 0xc0000300, 100) ==
           -ECANCELED);
    assert(wakes == 1u);
    memset(&cb, 0, sizeof(cb));
    regs[0x00u / 4] = 0;
    regs[0x04u / 4] = 0;
    assert(bcm2835_dma_memcpy_start(&channel, destination, 0xc0000100,
                                    source, 0xc0000200, 64, &cb,
                                    0xc0000300) == 0);
    assert(cb.destination == 0xc0000100 && cb.length == 64u);
    regs[0x00u / 4] = 1u << 2;
    regs[0x04u / 4] = 0;
    assert(bcm2835_dma_channel_interrupt(&channel) == 0);
    assert(bcm2835_dma_memcpy_wait(&channel, destination, 64, 100) == 0);
    {
      struct bcm2835_dma_cb_s chain[3];
      struct bcm2835_dma_segment_s segments[3] =
        {
          {destination, 0xc0000100, source, 0xc0000200, 32},
          {destination + 64, 0xc0000140, source + 64, 0xc0000240, 48},
          {destination + 128, 0xc0000180, source + 128, 0xc0000280, 16}
        };

      regs[0x00u / 4] = 0;
      regs[0x04u / 4] = 0;
      wait_result = -ECANCELED;
      complete_on_wait = 0;
      channel.irq_pending = false;
      channel.irq_complete = false;
      assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                   0xc0000300, 100) == -ECANCELED);
      wait_result = 0;
      complete_on_wait = 1;
      complete_addr_zero = 1;
      regs[0x00u / 4] = 0;
      regs[0x04u / 4] = 0;
      assert(bcm2835_dma_memcpy_sg(&channel, segments, 3, chain,
                                   0xc0000300, 100) == 0);
      complete_on_wait = 0;
    }
    assert(bcm2835_dma_memcpy_wait(NULL, destination, 64, 100) == -EINVAL);
    assert(bcm2835_dma_memcpy_start(&channel, NULL, 0xc0000100,
                                    source, 0xc0000200, 64, &cb,
                                    0xc0000300) == -EINVAL);
    assert(bcm2835_dma_memcpy_start(&channel, destination, 0xc0000100,
                                    NULL, 0xc0000200, 64, &cb,
                                    0xc0000300) == -EINVAL);
    assert(bcm2835_dma_memcpy_wait(&channel, destination, 64, 0) ==
           -EINVAL);
    regs[0x00u / 4] = 0;
    regs[0x04u / 4] = 0;
    wait_result = -ETIMEDOUT;
    complete_on_wait = 0;
    {
      unsigned int before = resets;
      assert(bcm2835_dma_memcpy_wait(&channel, destination, 64, 100) ==
             -ETIMEDOUT);
      assert(resets > before);
    }
    wait_result = 0;

    wait_result = 0;
    complete_on_wait = 1;
    complete_addr_zero = 1;
    assert(bcm2835_dma_memcpy(&channel, destination, 0xc0000100, source,
                              0xc0000200, 64, &cb, 0xc0000300, 100) ==
           0);
    assert(!channel.irq_pending && channel.irq_complete);
    complete_on_wait = 0;
    irq_channel = NULL;
    bcm2835_dma_channel_disable_irq(&channel);
    assert(channel.event.lock == NULL && !channel.irq_pending &&
           !channel.irq_complete && channel.irq_error == 0);
    auto_complete = 1;
    manual_cs = 0;
  }

  puts("BCM2835 DMA driver tests passed.");
  return 0;
}
