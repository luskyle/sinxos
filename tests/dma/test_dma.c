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
static int active_cs_reads;
static int error_mode;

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

  if (address == BASE + 0x00u && value == 1u)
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
  *reg = value;
  if (address == BASE + 0x00u && (value & (1u << 31)) != 0)
    {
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

  puts("BCM2835 DMA driver tests passed.");
  return 0;
}
