/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include "drivers/spi/bcm2711_aux_spi.h"

struct aux_packet_s { uint8_t bytes[3]; unsigned int length, done; uint32_t rx; };
struct aux_model_s
{
  uint32_t control[2], original[2], tx[4], rx[4];
  unsigned int tx_head, tx_count, rx_head, rx_count;
  struct aux_packet_s word;
  uint8_t wire[65535];
  unsigned int clocks, words, selects, deselects, cs_calls, gpio_edges;
  unsigned int operations, writes, reads, barriers, relaxes, now_calls;
  unsigned int fail_at, drop_at, late_at, backwards_at, positive_at;
  unsigned int expected_chip, expected_speed, expected_mode, expected_hold;
  unsigned int expected_length, pace, burst, peak_rx, peak_pending;
  unsigned int select_delay, deselect_delay, idle_tail;
  uint32_t parent_rates[4];
  unsigned int parent_count, parent_edges, fastest_ceiling;
  uint64_t now;
  bool active_word, selected, effect, frozen, stall, persistent;
  bool busy_after_stop, stop_stuck, injected, extra_rx, reenter, allow_busy_abort;
  struct bcm2711_aux_spi_s *controller;
};

static uint8_t aux_source(unsigned int index)
{ return (uint8_t)(index * 37 + 0xa9); }
static bool aux_step(struct aux_model_s *m)
{
  m->operations++;
  assert(m->operations < 3000000);
  if (m->operations == m->late_at) { m->now += 1000001; }
  bool bad = m->fail_at && (m->operations == m->fail_at ||
                              (m->persistent && m->operations >= m->fail_at));
  if (bad) { m->injected = true; }
  return bad;
}
static bool aux_busy(struct aux_model_s *m)
{ return m->active_word || m->tx_count || m->idle_tail || m->stop_stuck; }
static uint64_t aux_now(void *arg)
{
  struct aux_model_s *m = arg; m->now_calls++;
  if (m->now_calls == m->backwards_at) { m->now -= 10; }
  else if (!m->frozen && m->now_calls % 16 == 0) { m->now++; }
  return m->now;
}
static int aux_read(void *arg, unsigned int offset, uint32_t *value)
{
  struct aux_model_s *m = arg;
  assert(offset == 0 || offset == 4 || offset == 8 || offset == 0x20);
  bool bad = aux_step(m); m->reads++;
  if (bad) { return -EIO; }
  if (offset == 0 || offset == 4) { *value = m->control[offset / 4]; }
  if (offset == 8)
    {
      *value = (m->tx_count << 24) | (m->rx_count << 16) |
        (m->tx_count == 4 ? 0x400 : 0) | (!m->tx_count ? 0x200 : 0) |
        (m->rx_count == 4 ? 0x100 : 0) | (!m->rx_count ? 0x80 : 0) |
        (aux_busy(m) ? 0x40 : 0) |
        (m->active_word ? (m->word.length - m->word.done) * 8 : 0);
    }
  if (offset == 0x20)
    {
      assert(m->selected && (m->control[0] & 0x800) && m->rx_count);
      *value = m->rx[m->rx_head++ % 4]; m->rx_count--;
    }
  return m->operations == m->positive_at ? 1 : 0;
}
static int aux_write(void *arg, unsigned int offset, uint32_t value)
{
  struct aux_model_s *m = arg;
  assert(offset == 0 || offset == 4 || offset == 0x20);
  bool bad = aux_step(m); m->writes++;
  if (m->operations != m->drop_at && (!bad || m->effect))
    {
      if (offset == 0)
        {
          if (m->selected)
            {
              /* GPIO is still active: keep SPI polarity, then stop/reset.
               * Never restore original (possibly different) polarity first. */
              assert((value & 0x80) == (m->expected_mode == 2 ? 0x80 : 0));
              assert((value & 0xa00) == 0x200);
            }
          if (value & 0x200)
            {
              if (!m->allow_busy_abort && m->clocks == m->expected_length)
                { assert(!m->active_word && !m->idle_tail); }
              m->tx_count = m->rx_count = m->tx_head = m->rx_head = 0;
              if (m->busy_after_stop) { m->stop_stuck = true; }
              else { m->active_word = false; m->idle_tail = 0; }
            }
          m->control[0] = value;
        }
      if (offset == 4)
        {
          assert(!(m->control[0] & 0x800) && !m->selected);
          m->control[1] = value;
        }
      if (offset == 0x20)
        {
          assert(m->selected && (m->control[0] & 0x800) &&
                 !(m->control[0] & 0x200) && m->control[1] == 2);
          unsigned int n = (value >> 24) / 8;
          assert(n >= 1 && n <= 3 && (value >> 24) == n * 8 && m->tx_count < 4);
          assert((value & ((UINT32_C(1) << (24 - n * 8)) - 1)) == 0);
          m->tx[(m->tx_head + m->tx_count++) % 4] = value;
          unsigned int pending = m->tx_count + m->rx_count + m->active_word;
          if (pending > m->peak_pending) { m->peak_pending = pending; }
        }
    }
  return bad ? -EIO : m->operations == m->positive_at ? 1 : 0;
}
static void aux_barrier(void *arg) { ((struct aux_model_s *)arg)->barriers++; }
static int aux_select(void *arg, unsigned int chip, bool on)
{
  struct aux_model_s *m = arg; assert(chip == m->expected_chip);
  if (on)
    {
      uint32_t expected = (m->expected_speed << 20) |
                          (m->expected_mode == 2 ? 0xe49c0 : 0xe4c40);
      unsigned int hold = m->expected_hold == 7 ? 3 : m->expected_hold == 4 ? 2 : m->expected_hold;
      expected |= hold << 12;
      assert(!m->selected && !m->tx_count && !m->rx_count && !aux_busy(m));
      assert(m->control[0] == expected && m->control[1] == 2);
      m->selects++; m->now += m->select_delay;
    }
  else
    {
      /* CS cannot be released on TX-empty while shifter/high-time is busy. */
      assert(!(m->control[0] & 0x800) && (m->control[0] & 0x200) && !aux_busy(m));
      m->deselects++; m->now += m->deselect_delay;
    }
  m->cs_calls++; bool bad = aux_step(m);
  if (m->operations != m->drop_at && (!bad || m->effect))
    {
      if (m->selected != on) { m->gpio_edges++; }
      m->selected = on;
    }
  return bad || m->operations == m->drop_at ? -EIO :
         m->operations == m->positive_at ? 1 : 0;
}
static void aux_load(struct aux_model_s *m)
{
  if (!m->active_word && m->tx_count)
    {
      uint32_t v = m->tx[m->tx_head++ % 4]; m->tx_count--;
      memset(&m->word, 0, sizeof(m->word)); m->word.length = (v >> 24) / 8;
      for (unsigned int i = 0; i < m->word.length; i++)
        { m->word.bytes[i] = v >> (16 - i * 8); }
      m->active_word = true; m->idle_tail = 0;
    }
}
static void aux_relax(void *arg)
{
  struct aux_model_s *m = arg; m->relaxes++;
  if (m->reenter)
    {
      m->reenter = false;
      struct bcm2711_aux_spi_transfer_s t = {.length = 1, .frequency = 10000000};
      struct bcm2711_aux_spi_result_s r;
      unsigned int before = m->operations;
      assert(bcm2711_aux_spi_transfer(m->controller, &t, 1000, &r) == -EBUSY);
      assert(bcm2711_aux_spi_recover(m->controller) == -EBUSY);
      assert(bcm2711_aux_spi_uninitialize(m->controller) == -EBUSY);
      assert(before == m->operations);
    }
  if (!(m->control[0] & 0x800) || m->stop_stuck) { return; }
  aux_load(m); /* Shifter may hold a word even with TX-empty asserted. */
  if (m->stall || m->relaxes % m->pace) { return; }
  for (unsigned int n = 0; n < m->burst; n++)
    {
      aux_load(m);
      if (!m->active_word)
        { if (m->idle_tail) { m->idle_tail--; } break; }
      assert(m->selected && m->clocks < m->expected_length);
      m->wire[m->clocks] = m->word.bytes[m->word.done++];
      m->word.rx = (m->word.rx << 8) | aux_source(m->clocks++);
      if (m->parent_count)
        {
          uint32_t div = 2 * ((m->control[0] >> 20) + 1);
          uint64_t ps = 0;
          for (unsigned int edge = 0; edge < 16; edge++)
            {
              uint32_t parent = m->parent_rates[m->parent_edges++ % m->parent_count];
              assert(parent);
              uint32_t rate = ((uint64_t)parent + div - 1) / div;
              if (rate > m->fastest_ceiling) { m->fastest_ceiling = rate; }
              ps += ((uint64_t)(div / 2) * UINT64_C(1000000000000) + parent - 1) / parent;
            }
          if (!m->frozen) { m->now += ps / 1000000; }
        }
      if (m->word.done == m->word.length)
        {
          assert(m->rx_count < 4); /* An overflow is a driver failure. */
          m->rx[(m->rx_head + m->rx_count++) % 4] = m->word.rx;
          if (m->rx_count > m->peak_rx) { m->peak_rx = m->rx_count; }
          m->words++; m->active_word = false; m->idle_tail = 2;
        }
    }
  if (m->extra_rx && m->clocks == m->expected_length && m->rx_count < 4)
    {
      m->rx[(m->rx_head + m->rx_count++) % 4] = 0x52; m->extra_rx = false;
    }
}
static struct bcm2711_aux_spi_config_s aux_setup(struct aux_model_s *m)
{
  memset(m, 0, sizeof(*m));
  m->control[0] = 0x257e0008; m->control[1] = 0x301;
  memcpy(m->original, m->control, sizeof(m->original));
  m->now = 1000; m->pace = 1; m->burst = 3;
  m->expected_speed = 12; m->expected_length = 1;
  return (struct bcm2711_aux_spi_config_s)
    {.ops = {aux_read, aux_write, aux_barrier, aux_now, aux_relax, aux_select, m},
     .parent_hz = 250000000, .chip_select_mask = 0x80000005, .poll_limit = 1000000};
}
