/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include "aux_model.h"

static unsigned int cases;
static void initialize(struct aux_model_s *m, struct bcm2711_aux_spi_s *c,
                        struct bcm2711_aux_spi_config_s *config)
{
  assert(!bcm2711_aux_spi_initialize(c, config));
  assert(!m->writes && !m->cs_calls && c->parent_is_ceiling == config->parent_is_ceiling);
  m->controller = c;
}
static void restored(struct aux_model_s *m, struct bcm2711_aux_spi_s *c)
{
  assert(!m->selected && !m->active_word && !m->tx_count && !m->rx_count && !aux_busy(m));
  assert(!c->fault && !c->active && !c->cs_pending);
  assert(!memcmp(m->control, m->original, sizeof(m->original)));
  assert(m->writes == m->barriers);
}
static void normal_cases(void)
{
  const unsigned int lengths[] = {1,2,3,4,11,12,13,63,64,65,257,65535};
  const unsigned int chips[] = {0,2,31};
  const unsigned int holds[] = {0,1,4,7};
  static uint8_t tx[65535], rx[65535];
  for (unsigned int ceiling = 0; ceiling < 2; ceiling++)
    for (unsigned int mode = 0; mode < 2; mode++)
      for (unsigned int cs = 0; cs < 3; cs++)
        for (unsigned int len = 0; len < 12; len++)
          for (unsigned int buffers = 0; buffers < 5; buffers++)
            {
              struct aux_model_s m; struct bcm2711_aux_spi_s c = {0};
              struct bcm2711_aux_spi_config_s config = aux_setup(&m);
              config.parent_is_ceiling = ceiling != 0;
              unsigned int n = lengths[len];
              m.expected_mode = mode * 2; m.expected_chip = chips[cs];
              m.expected_hold = holds[len % 4]; m.expected_length = n;
              for (unsigned int i = 0; i < n; i++) { tx[i] = i * 17 + 3; rx[i] = 0; }
              struct bcm2711_aux_spi_transfer_s t =
                {.tx = buffers == 1 || buffers == 3 ? NULL : tx,
                 .rx = buffers == 2 || buffers == 3 ? NULL : buffers == 4 ? tx : rx,
                 .length = n, .frequency = 10000000, .mode = mode * 2,
                 .chip_select = chips[cs], .dout_hold_cycles = m.expected_hold};
              initialize(&m, &c, &config); m.reenter = true;
              if (buffers == 3 && n >= 12) { m.pace = 5; m.burst = 60; }
              struct bcm2711_aux_spi_result_s r;
              assert(!bcm2711_aux_spi_transfer(&c, &t, 1000000, &r));
              assert(r.tx_bytes == n && r.rx_bytes == n && r.restored && !r.error &&
                     !r.cleanup_error && r.frequency_is_ceiling == (ceiling != 0) &&
                     r.actual_frequency == (ceiling ? 0 : 250000000 / 26) &&
                     r.frequency_ceiling == (250000000 + 25) / 26 &&
                     m.clocks == n && m.words == (n + 2) / 3 && m.selects == 1 &&
                     m.deselects == 1 && m.gpio_edges == 2 && m.peak_pending <= 4);
              if (buffers == 3 && n >= 12) { assert(m.peak_rx == 4); }
              for (unsigned int i = 0; i < n; i++)
                {
                  assert(m.wire[i] == (t.tx ? (uint8_t)(i * 17 + 3) : 255));
                  if (t.rx) { assert(t.rx[i] == aux_source(i)); }
                }
              restored(&m, &c); assert(!bcm2711_aux_spi_uninitialize(&c)); cases++;
            }
}
static void admission(void)
{
  for (unsigned int v = 0; v < 16; v++)
    {
      struct aux_model_s m; struct bcm2711_aux_spi_s c = {0};
      struct bcm2711_aux_spi_config_s config = aux_setup(&m);
      if (v == 0) m.control[0] |= 0x800;
      if (v == 1) m.control[0] |= 0x200;
      if (v == 2) m.control[0] = (m.control[0] & ~63u) | 33;
      if (v == 3) m.control[0] = (m.control[0] & ~0x4000u) | 0x8000u;
      if (v == 4) m.control[1] |= 0x40;
      if (v == 5) m.control[1] |= 0x80;
      if (v == 6) m.control[1] |= 4;
      if (v == 7) m.control[1] |= 0x800;
      if (v == 8) m.tx_count = 1;
      if (v == 9) m.rx_count = 1;
      if (v == 10) m.idle_tail = 2;
      if (v >= 11 && v <= 13) m.fail_at = v - 10;
      if (v == 14) config.chip_select_mask = 0;
      if (v == 15) config.parent_hz = 0;
      assert(bcm2711_aux_spi_initialize(&c, &config) < 0);
      assert(!c.identity && !m.writes && !m.cs_calls); cases++;
    }
  for (unsigned int v = 0; v < 8; v++)
    {
      struct aux_model_s m; struct bcm2711_aux_spi_s c = {0};
      struct bcm2711_aux_spi_config_s config = aux_setup(&m);
      if (v == 0) config.ops.read = NULL;
      if (v == 1) config.ops.write = NULL;
      if (v == 2) config.ops.barrier = NULL;
      if (v == 3) config.ops.now_us = NULL;
      if (v == 4) config.ops.relax = NULL;
      if (v == 5) config.ops.select = NULL;
      if (v == 6) config.poll_limit = 31;
      if (v == 7) config.poll_limit = 10000001;
      assert(bcm2711_aux_spi_initialize(&c, &config) == -EINVAL);
      assert(!c.identity && !m.operations); cases++;
    }
}
static void invalid(void)
{
  struct aux_model_s m; struct bcm2711_aux_spi_s c = {0};
  struct bcm2711_aux_spi_config_s config = aux_setup(&m); initialize(&m, &c, &config);
  uint8_t b[64] = {0};
  struct bcm2711_aux_spi_transfer_s t = {.tx = b, .rx = b, .length = 1, .frequency = 10000000};
  struct bcm2711_aux_spi_result_s r;
  unsigned int before = m.operations;
  struct bcm2711_aux_spi_s copy = c;
  assert(bcm2711_aux_spi_transfer(NULL, &t, 1000, &r) == -ENODEV);
  assert(bcm2711_aux_spi_transfer(&copy, &t, 1000, &r) == -ENODEV);
  assert(bcm2711_aux_spi_transfer(&c, NULL, 1000, &r) == -EINVAL);
  assert(bcm2711_aux_spi_transfer(&c, &t, 1000, NULL) == -EINVAL);
  assert(bcm2711_aux_spi_transfer(&c, &t, 0, &r) == -EINVAL);
  assert(bcm2711_aux_spi_transfer(&c, &t, 1000001, &r) == -EINVAL);
  t.mode = 1; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -ENOTSUP);
  t.mode = 3; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -ENOTSUP);
  t.mode = 4; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EINVAL); t.mode = 0;
  t.frequency = 0; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EINVAL);
  t.frequency = 1000; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -ERANGE); t.frequency = 10000000;
  t.length = 0; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EINVAL);
  t.length = 65536; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EINVAL); t.length = 8;
  t.rx = b + 1; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EINVAL); t.rx = b;
  t.tx = (void *)(UINTPTR_MAX - 3); assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EOVERFLOW); t.tx = b;
  t.rx = (void *)(UINTPTR_MAX - 3); assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EOVERFLOW); t.rx = b;
  t.chip_select = 1; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -ENODEV);
  t.chip_select = 32; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EINVAL); t.chip_select = 0;
  t.dout_hold_cycles = 2; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EINVAL); t.dout_hold_cycles = 0;
  t.rx = (void *)&c.ops; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EINVAL); t.rx = b;
  t.tx = (void *)&c; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EINVAL); t.tx = b;
  t.rx = (void *)&t; assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EINVAL); t.rx = b;
  assert(bcm2711_aux_spi_transfer(&c, &t, 1000, (void *)b) == -EINVAL);
  assert(bcm2711_aux_spi_transfer(&c, &t, 1000, (void *)&c) == -EINVAL);
  assert(bcm2711_aux_spi_transfer(&c, (void *)&c, 1000, &r) == -EINVAL);
  assert(bcm2711_aux_spi_initialize(&c, &config) == -EBUSY);
  assert(before == m.operations && !m.writes && !m.cs_calls);
  assert(!bcm2711_aux_spi_uninitialize(&c)); cases += 26;
}
static unsigned int baseline(void)
{
  struct aux_model_s m; struct bcm2711_aux_spi_s c = {0};
  struct bcm2711_aux_spi_config_s config = aux_setup(&m); initialize(&m, &c, &config);
  struct bcm2711_aux_spi_transfer_s t = {.length = 13, .frequency = 10000000};
  struct bcm2711_aux_spi_result_s r; m.expected_length = 13;
  unsigned int before = m.operations;
  assert(!bcm2711_aux_spi_transfer(&c, &t, 10000, &r));
  unsigned int n = m.operations - before;
  restored(&m, &c); assert(!bcm2711_aux_spi_uninitialize(&c)); return n;
}
static void faults(void)
{
  unsigned int count = baseline();
  for (unsigned int effect = 0; effect < 5; effect++)
    for (unsigned int n = 1; n <= count; n++)
      {
        struct aux_model_s m; struct bcm2711_aux_spi_s c = {0};
        struct bcm2711_aux_spi_config_s config = aux_setup(&m); initialize(&m, &c, &config);
        m.expected_length = 13; m.effect = effect == 1; m.allow_busy_abort = true;
        if (effect == 2) m.drop_at = m.operations + n;
        else if (effect == 3) m.positive_at = m.operations + n;
        else m.fail_at = m.operations + n;
        m.persistent = effect == 4;
        uint8_t b[15]; memset(b, 0x66, sizeof(b));
        struct bcm2711_aux_spi_transfer_s t = {.rx = b + 1, .length = 13, .frequency = 10000000};
        struct bcm2711_aux_spi_result_s r;
        int ret = bcm2711_aux_spi_transfer(&c, &t, 10000, &r);
        /* A dropped read has no effect; a redundant/idempotent write can
         * legitimately be unobservable. Explicit errors must always fail. */
        if (effect != 2) { assert(ret < 0 && (m.injected || effect == 3)); }
        assert(!c.active && m.selects <= 1 && b[0] == 0x66 && b[14] == 0x66);
        assert(r.rx_bytes <= 13 && r.tx_bytes <= 13);
        for (unsigned int i = 0; i < 13; i++) { assert(b[i+1] == (i < r.rx_bytes ? aux_source(i) : 0x66)); }
        if (c.fault)
          {
            unsigned int before = m.operations;
            assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) == -EUCLEAN);
            assert(bcm2711_aux_spi_uninitialize(&c) == -EUCLEAN && before == m.operations);
            if (effect == 4)
              {
                assert(bcm2711_aux_spi_recover(&c) == -EUCLEAN);
                assert(c.fault && c.identity == &c);
              }
            m.fail_at = m.drop_at = 0;
            assert(!bcm2711_aux_spi_recover(&c));
          }
        restored(&m, &c); assert(!bcm2711_aux_spi_uninitialize(&c)); cases++;
      }
  printf("AUX SPI fault sweep: %u MMIO/CS boundaries, no-effect/applied errors, silent drops, positive callbacks and persistent faults.\n", count);
}
static void timing(void)
{
  for (unsigned int v = 0; v < 11; v++)
    {
      struct aux_model_s m; struct bcm2711_aux_spi_s c = {0};
      struct bcm2711_aux_spi_config_s config = aux_setup(&m); config.poll_limit = 1000;
      config.parent_is_ceiling = true; initialize(&m, &c, &config);
      m.expected_length = 13; m.allow_busy_abort = true;
      struct bcm2711_aux_spi_transfer_s t = {.length = 13, .frequency = 10000000};
      struct bcm2711_aux_spi_result_s r;
      if (v == 0) m.stall = true;
      if (v == 1) { m.stall = true; m.frozen = true; }
      if (v == 2) m.backwards_at = m.now_calls + 30;
      if (v == 3) m.late_at = m.operations + 15;
      if (v == 4) m.select_delay = 1001;
      if (v == 5) m.deselect_delay = 10001;
      if (v == 6) m.extra_rx = true;
      if (v == 7) m.busy_after_stop = true;
      if (v == 8) m.positive_at = m.operations + 1;
      if (v == 9) m.control[1] ^= 1; /* Unknown initial drift: no writes. */
      if (v == 10)
        { m.parent_count = 2; m.parent_rates[0] = 250000000; m.parent_rates[1] = 100; }
      assert(bcm2711_aux_spi_transfer(&c, &t, 1000, &r) < 0);
      assert(r.frequency_is_ceiling && !r.actual_frequency && r.frequency_ceiling == (250000000 + 25) / 26);
      if (v == 9) { assert(!m.writes && !m.cs_calls); }
      if (v == 7) { assert(c.fault && c.cs_pending && m.selected && !m.deselects); }
      if (c.fault)
        {
          m.fail_at = m.drop_at = 0; m.busy_after_stop = m.stop_stuck = false;
          m.deselect_delay = 0;
          assert(!bcm2711_aux_spi_recover(&c));
        }
      restored(&m, &c); assert(!bcm2711_aux_spi_uninitialize(&c)); cases++;
    }
  const uint32_t parents[] = {1,8192,8193,250000000,UINT32_MAX};
  const uint32_t rates[] = {1,1,2,UINT32_MAX,524288};
  const uint32_t speeds[] = {0,4095,2048,0,4095};
  for (unsigned int i = 0; i < 5; i++)
    {
      struct aux_model_s m; struct bcm2711_aux_spi_s c = {0};
      struct bcm2711_aux_spi_config_s config = aux_setup(&m);
      config.parent_hz = parents[i]; m.expected_speed = speeds[i]; initialize(&m, &c, &config);
      struct bcm2711_aux_spi_transfer_s t = {.length = 1, .frequency = rates[i]};
      struct bcm2711_aux_spi_result_s r;
      assert(!bcm2711_aux_spi_transfer(&c, &t, 10000, &r));
      assert(r.frequency_ceiling <= rates[i] && !r.frequency_is_ceiling &&
             r.actual_frequency == parents[i] / (2 * (speeds[i] + 1)));
      restored(&m, &c); assert(!bcm2711_aux_spi_uninitialize(&c)); cases++;
    }
  struct aux_model_s m; struct bcm2711_aux_spi_s c = {0};
  struct bcm2711_aux_spi_config_s config = aux_setup(&m); config.parent_is_ceiling = true;
  initialize(&m, &c, &config); m.expected_length = 65; m.parent_count = 3;
  m.parent_rates[0] = 125000000; m.parent_rates[1] = 250000000; m.parent_rates[2] = 62500000;
  struct bcm2711_aux_spi_transfer_s t = {.length = 65, .frequency = 10000000};
  struct bcm2711_aux_spi_result_s r;
  assert(!bcm2711_aux_spi_transfer(&c, &t, 10000, &r));
  assert(m.parent_edges == 65 * 16 && m.fastest_ceiling == (250000000 + 25) / 26 &&
         !r.actual_frequency && r.frequency_is_ceiling);
  restored(&m, &c); assert(!bcm2711_aux_spi_uninitialize(&c)); cases++;
}
int main(void)
{
  normal_cases(); admission(); invalid(); faults(); timing();
  printf("BCM2711 AUX SPI core passed: %u scenarios, GPIO CS, 4-entry packet FIFO, "
         "mode0/2, timing, partial receive, bounded cleanup and retained faults.\n", cases);
  return 0;
}
