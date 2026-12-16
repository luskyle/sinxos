/****************************************************************************
 * tests/genet/test_dma.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_genet.h"
#include "drivers/net/bcmgenet/bcmgenet_dma.h"

#define BASE 0xfd580000u
#define MAC_CMD 0x808u
#define RX_CTRL 0x3044u
#define RX_STATUS 0x3048u
#define TX_CTRL 0x5044u
#define TX_STATUS 0x5048u
#define DRAIN_EVENT 0xffffffffu

static uint32_t registers[0x504cu / 4];
static unsigned int events[8];
static unsigned int event_count;
static unsigned int waits;
static int stall_rx;
static int stall_tx;
static int drop_write;
static unsigned int tx_ready_after;
static unsigned int tx_status_reads;

uint32_t getreg32(unsigned long address)
{
  assert(address >= BASE && address - BASE < sizeof(registers));
  assert((address & 3u) == 0);
  if (address == BASE + TX_STATUS && tx_ready_after != 0 &&
      ++tx_status_reads >= tx_ready_after)
    {
      registers[TX_STATUS / 4] = 1;
    }

  return registers[(address - BASE) / 4];
}

void putreg32(uint32_t value, unsigned long address)
{
  unsigned int offset = (unsigned int)(address - BASE);

  assert(offset == MAC_CMD || offset == RX_CTRL || offset == TX_CTRL);
  assert(event_count < sizeof(events) / sizeof(events[0]));
  events[event_count++] = offset;
  if (drop_write)
    {
      return;
    }

  registers[offset / 4] = value;
  if (offset == TX_CTRL && !stall_tx)
    {
      registers[TX_STATUS / 4] = 1;
    }
  else if (offset == RX_CTRL && !stall_rx)
    {
      registers[RX_STATUS / 4] = 1;
    }
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 10);
  waits++;
}

void up_mdelay(unsigned int milliseconds)
{
  assert(milliseconds == 10);
  assert(event_count < sizeof(events) / sizeof(events[0]));
  events[event_count++] = DRAIN_EVENT;
}

void up_clean_dcache(uintptr_t start, uintptr_t end)
{
  (void)start;
  (void)end;
}

void up_invalidate_dcache(uintptr_t start, uintptr_t end)
{
  (void)start;
  (void)end;
}

void up_flush_dcache(uintptr_t start, uintptr_t end)
{
  (void)start;
  (void)end;
}

int raspi4b_genet_dma_stop_selftest(
  const struct raspi4b_genet_resources_s *resources);

static void reset(void)
{
  memset(registers, 0, sizeof(registers));
  memset(events, 0, sizeof(events));
  registers[MAC_CMD / 4] = 0x0b;
  registers[TX_CTRL / 4] = 0x20001;
  registers[RX_CTRL / 4] = 0x20001;
  event_count = waits = 0;
  stall_rx = stall_tx = drop_write = 0;
  tx_ready_after = tx_status_reads = 0;
}

int main(void)
{
  struct raspi4b_genet_resources_s resources =
    {
      .address = BASE,
      .size = 0x10000
    };

  reset();
  assert(bcmgenet_dma_stop(0) == -EINVAL);
  assert(bcmgenet_dma_stop(BASE + 1) == -EINVAL);
  assert(bcmgenet_dma_stop(UINTPTR_MAX - 3) == -EINVAL);
  assert(event_count == 0);
  assert(raspi4b_genet_dma_stop_selftest(NULL) == -EINVAL);
  assert(raspi4b_genet_dma_stop_selftest(&resources) == -EBUSY);
  assert(event_count == 0);

  assert(bcmgenet_dma_stop(BASE) == 0);
  assert(event_count == 5 && waits == 0);
  assert(events[0] == MAC_CMD && events[1] == TX_CTRL &&
         events[2] == DRAIN_EVENT && events[3] == RX_CTRL &&
         events[4] == MAC_CMD);
  assert(registers[MAC_CMD / 4] == 8);
  assert(registers[TX_CTRL / 4] == 0x20000);
  assert(registers[RX_CTRL / 4] == 0x20000);
  event_count = 0;
  assert(raspi4b_genet_dma_stop_selftest(&resources) == 0);
  assert(event_count == 1 && events[0] == DRAIN_EVENT);

  reset();
  stall_tx = 1;
  tx_ready_after = 500;
  assert(bcmgenet_dma_stop(BASE) == 0);
  assert(waits == 499);

  reset();
  stall_tx = 1;
  assert(bcmgenet_dma_stop(BASE) == -ETIMEDOUT);
  assert(event_count == 2 && waits == 500);
  assert(registers[RX_CTRL / 4] == 0x20001);
  assert(registers[MAC_CMD / 4] == 9);

  reset();
  stall_rx = 1;
  assert(bcmgenet_dma_stop(BASE) == -ETIMEDOUT);
  assert(event_count == 4 && waits == 500);
  assert(events[2] == DRAIN_EVENT && registers[MAC_CMD / 4] == 9);

  reset();
  drop_write = 1;
  assert(bcmgenet_dma_stop(BASE) == -EIO);
  assert(event_count == 1 && events[0] == MAC_CMD);

  reset();
  registers[TX_STATUS / 4] = UINT32_MAX;
  stall_tx = 1;
  assert(bcmgenet_dma_stop(BASE) == -EIO);
  assert(event_count == 2);

  puts("GENET DMA stop tests passed.");
  return 0;
}
