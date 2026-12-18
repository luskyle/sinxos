/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include "drivers/spi/bcm2711_spi.h"

struct model_s
{
  uint32_t registers[6], original[6];
  uint8_t tx[64], rx[64], sent[65535];
  unsigned int tx_head, tx_count, rx_head, rx_count, clocks;
  unsigned int operations, writes, barriers, starts, stops, selects;
  unsigned int operation_limit;
  unsigned int fail_at, drop_at, late_at, backwards_at, now_calls;
  unsigned int expected_control, expected_divider, expected_length;
  unsigned int relaxes, pace, burst, peak_tx, peak_rx;
  uint64_t now;
  /* Optional independent parent source. Change on EVERY half SCLK cycle,
   * while the physical divider continues counting without reprogramming.
   * Existing FIFO scenarios leave this disabled.
   */
  uint32_t parent_rates[5], fastest_sclk_ceiling;
  unsigned int parent_rate_count, parent_edges;
  uint64_t parent_time_ps, shortest_half_ps;
  bool effect, stall, frozen, no_done, extra_rx, reenter;
  struct bcm2711_spi_s *controller;
};

static uint8_t source(unsigned int index)
{ return (uint8_t)(index * 47u + 0x93u); }

static uint64_t now_us(void *arg)
{
  struct model_s *m = arg;
  m->now_calls++;
  if (m->now_calls == m->backwards_at) { m->now -= 10; }
  else if (!m->frozen) { m->now++; }
  return m->now;
}

static int read_reg(void *arg, unsigned int offset, uint32_t *value)
{
  struct model_s *m = arg;
  assert(offset < 0x18 && offset % 4 == 0);
  m->operations++;
  assert(!m->operation_limit || m->operations <= m->operation_limit);
  if (m->operations == m->late_at) { m->now += 1000000; }
  if (m->operations == m->fail_at) { return -EIO; }
  if (offset == 0)
    {
      *value = m->registers[0];
      if (m->rx_count) { *value |= 0x20000; }
      if (m->tx_count < 64) { *value |= 0x40000; }
      if (m->rx_count >= 48) { *value |= 0x80000; }
      if (m->rx_count == 64) { *value |= 0x100000; }
      if ((m->registers[0] & 0x80) && !m->tx_count && !m->no_done)
        { *value |= 0x10000; }
    }
  else if (offset == 4)
    {
      assert((m->registers[0] & 0x80) && m->rx_count);
      *value = m->rx[m->rx_head++ % 64];m->rx_count--;
    }
  else { *value = m->registers[offset / 4]; }
  return 0;
}

static int write_reg(void *arg, unsigned int offset, uint32_t value)
{
  struct model_s *m = arg;
  assert(offset < 0x18 && offset % 4 == 0);
  m->operations++;m->writes++;
  assert(!m->operation_limit || m->operations <= m->operation_limit);
  bool failure = m->operations == m->fail_at;
  if (m->operations == m->drop_at || (failure && !m->effect))
    { return failure ? -EIO : 0; }
  if (offset == 0)
    {
      assert((value & ~0xbfU) == 0); /* No DMA, IRQ, polarity or alternate mode. */
      bool was = (m->registers[0] & 0x80) != 0, up = (value & 0x80) != 0;
      if (!was && up)
        {
          assert((value & 0x0f) == m->expected_control);
          assert(m->registers[2] == m->expected_divider);
          m->starts++;m->selects++;m->clocks = 0;
        }
      if (was && !up) { m->stops++; }
      if (value & 0x10) { m->tx_count = 0;m->tx_head = 0; }
      if (value & 0x20) { m->rx_count = 0;m->rx_head = 0; }
      m->registers[0] = value & ~0x30U;
    }
  else if (offset == 4)
    {
      /* With TA=0 this register means packed DLEN/CS, not a byte. */
      assert((m->registers[0] & 0x80) && m->tx_count < 64 && value <= 255);
      m->tx[(m->tx_head + m->tx_count++) % 64] = value;
      if (m->tx_count > m->peak_tx) { m->peak_tx = m->tx_count; }
    }
  else
    {
      assert(!(m->registers[0] & 0x80)); /* No config changes before stop proof. */
      m->registers[offset / 4] = value;
    }
  return failure ? -EIO : 0;
}

static void barrier(void *arg) { ((struct model_s *)arg)->barriers++; }

static void relax(void *arg)
{
  struct model_s *m = arg;
  if (m->reenter)
    {
      m->reenter = false;
      struct bcm2711_spi_transfer_s t = {.length = 1, .frequency = 1000000};
      struct bcm2711_spi_result_s r;
      unsigned int before = m->operations;
      assert(bcm2711_spi_transfer(m->controller, &t, 1000, &r) == -EBUSY);
      assert(bcm2711_spi_recover(m->controller) == -EBUSY);
      assert(bcm2711_spi_uninitialize(m->controller) == -EBUSY);
      assert(m->operations == before);
    }
  if (!(m->registers[0] & 0x80) || m->stall || ++m->relaxes % m->pace)
    { return; }
  /* Normal SPI has no automatic DLEN stop; TA is owned by software. */
  for (unsigned int n = 0; n < m->burst && m->tx_count && m->rx_count < 64; n++)
    {
      assert(m->clocks < m->expected_length);
      if (m->parent_rate_count)
        {
          unsigned int div = m->registers[2] ? m->registers[2] : 65536;
          uint64_t byte_ps = 0;
          assert(m->parent_rate_count <= 5 && div >= 2 && !(div & 1));
          for (unsigned int edge = 0; edge < 16; edge++)
            {
              uint32_t parent = m->parent_rates[m->parent_edges++ %
                                                m->parent_rate_count];
              assert(parent);
              uint32_t rate = ((uint64_t)parent + div - 1) / div;
              if (rate > m->fastest_sclk_ceiling) { m->fastest_sclk_ceiling = rate; }
              uint64_t ps = ((uint64_t)(div / 2) * UINT64_C(1000000000000) +
                             parent - 1) / parent;
              if (!m->shortest_half_ps || ps < m->shortest_half_ps)
                { m->shortest_half_ps = ps; }
              byte_ps += ps;
            }
          m->parent_time_ps += byte_ps;
          m->now += byte_ps / 1000000; /* Independent wall-clock delay. */
        }
      m->sent[m->clocks] = m->tx[m->tx_head++ % 64];m->tx_count--;
      m->rx[(m->rx_head + m->rx_count++) % 64] = source(m->clocks++);
    }
  if (m->rx_count > m->peak_rx) { m->peak_rx = m->rx_count; }
  if (m->extra_rx && m->clocks == m->expected_length && m->rx_count < 64)
    {
      m->rx[(m->rx_head + m->rx_count++) % 64] = 0x42;
      m->extra_rx = false;
    }
}

static struct bcm2711_spi_ops_s setup(struct model_s *m)
{
  memset(m, 0, sizeof(*m));
  m->registers[0] = 0x0c; /* Quiesced mode 3, CS0, active low. */
  m->registers[2] = 200;m->registers[3] = 73;
  m->registers[4] = 9;m->registers[5] = 0x30201008;
  memcpy(m->original, m->registers, sizeof(m->original));
  m->expected_divider = 26;m->expected_length = 1;
  m->pace = 1;m->burst = 7;
  return (struct bcm2711_spi_ops_s){read_reg,write_reg,barrier,now_us,relax,m};
}

