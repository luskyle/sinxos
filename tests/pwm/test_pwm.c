/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include "pwm_model.h"

static unsigned int cases;

static void initialize(struct pwm_model_s *m, struct bcm2711_pwm_s *c,
                       bool ceiling)
{
  struct bcm2711_pwm_ops_s ops = pwm_ops(m);
  assert(!(ceiling ? bcm2711_pwm_initialize_ceiling(c, &ops, 100000000) :
                     bcm2711_pwm_initialize(c, &ops, 100000000)));
  assert(c->identity == c && c->parent_is_ceiling == ceiling &&
         m->writes == 0 && !c->fault && !c->active);
}

static void quiescent(struct pwm_model_s *m, struct bcm2711_pwm_s *c)
{
  assert(m->control == m->original_control &&
         m->dmac == m->original_dmac &&
         m->range[0] == m->original_range[0] &&
         m->range[1] == m->original_range[1] &&
         m->data[0] == m->original_data[0] &&
         m->data[1] == m->original_data[1] &&
         m->writes == m->barriers && !c->fault && !c->active &&
         (m->status_flags == 0));
}

static void normal(void)
{
  struct pwm_model_s m;
  struct bcm2711_pwm_s c = {0};
  pwm_setup(&m);
  initialize(&m, &c, false);
  struct bcm2711_pwm_config_s cfg =
  {
    .channel =
    {
      {.range = 10, .duty = 3, .enabled = true,
       .inverted = true, .idle_high = true},
      {.range = 20, .duty = 20, .enabled = false,
       .inverted = false, .idle_high = false}
    }
  };
  m.controller = &c; m.reenter = true;
  assert(!bcm2711_pwm_apply(&c, &cfg));
  assert(m.reentered);
  assert(m.range[0] == 10 && m.data[0] == 3 &&
         m.range[1] == 20 && m.data[1] == 20 &&
         m.control == 0x19 &&
         (m.control & 0x0101) == 1 && (m.control & 0x80) == 0 &&
         (m.control & 0x08) != 0 && (m.control & 0x10) != 0);
  assert(m.writes == m.barriers && m.writes == 5 && !c.fault);
  assert(m.events[0] == 0x10 && m.events[1] == 0x14 &&
         m.events[2] == 0x20 && m.events[3] == 0x24 &&
         m.events[4] == 0x00);

  /* A second update must disable the active word before changing RNG/DAT. */
  cfg.channel[0].enabled = false;
  cfg.channel[0].inverted = false;
  cfg.channel[0].idle_high = false;
  cfg.channel[1].enabled = true;
  cfg.channel[1].inverted = true;
  cfg.channel[1].duty = 7;
  m.event_count = 0;
  assert(!bcm2711_pwm_apply(&c, &cfg));
  assert(m.events[0] == 0x00 && m.control == 0x1100);
  assert((m.control & 0x0101) == 0x0100 &&
         m.range[1] == 20 && m.data[1] == 7);
  assert(bcm2711_pwm_uninitialize(&c) == -EBUSY);
  assert(!bcm2711_pwm_restore(&c));
  quiescent(&m, &c);
  assert(!bcm2711_pwm_uninitialize(&c));
  assert(c.identity == NULL);
  cases++;

  pwm_setup(&m);
  initialize(&m, &c, true);
  cfg.channel[0].enabled = true;
  cfg.channel[1].enabled = true;
  cfg.channel[1].inverted = false;
  cfg.channel[1].idle_high = true;
  assert(!bcm2711_pwm_apply(&c, &cfg));
  assert((m.control & 0x0101) == 0x0101 && m.control == 0x0901);
  assert(!bcm2711_pwm_restore(&c));
  quiescent(&m, &c);
  assert(!bcm2711_pwm_uninitialize(&c));
  cases++;
}

static void invalid(void)
{
  struct pwm_model_s m;
  struct bcm2711_pwm_s c = {0};
  struct bcm2711_pwm_config_s cfg =
    {{{10, 3, true, false, false}, {20, 7, true, true, false}}};
  pwm_setup(&m);
  initialize(&m, &c, false);
  struct bcm2711_pwm_config_s copy = cfg;
  assert(bcm2711_pwm_apply(NULL, &cfg) == -ENODEV);
  assert(bcm2711_pwm_apply(&c, NULL) == -EINVAL);
  assert(bcm2711_pwm_apply(&c, (void *)&c) == -EINVAL);
  cfg.channel[0].range = 1; cfg.channel[0].duty = 1;
  assert(bcm2711_pwm_apply(&c, &cfg) == -EINVAL);
  cfg = copy; cfg.channel[0].duty = 11;
  assert(bcm2711_pwm_apply(&c, &cfg) == -EINVAL);
  cfg = copy; cfg.channel[1].range = UINT32_MAX; cfg.channel[1].duty = 0;
  assert(!bcm2711_pwm_apply(&c, &cfg));
  assert(!bcm2711_pwm_restore(&c));
  assert(bcm2711_pwm_restore(NULL) == -ENODEV);
  assert(bcm2711_pwm_recover(NULL) == -ENODEV);
  assert(bcm2711_pwm_uninitialize(NULL) == -ENODEV);
  assert(bcm2711_pwm_initialize(&c, NULL, 100000000) == -EINVAL);
  assert(bcm2711_pwm_initialize(&c, &(struct bcm2711_pwm_ops_s){0},
                                100000000) == -EINVAL);
  assert(bcm2711_pwm_initialize(&c, &(struct bcm2711_pwm_ops_s){0}, 0) == -EINVAL);
  assert(bcm2711_pwm_initialize(&c, &c.ops, 100000000) == -EBUSY);
  assert(bcm2711_pwm_initialize_ceiling(&c, &(struct bcm2711_pwm_ops_s){0},
                                        0) == -EINVAL);
  quiescent(&m, &c);
  assert(!bcm2711_pwm_uninitialize(&c));
  cases++;
}

static void admission(void)
{
  for (unsigned int v = 0; v < 17; v++)
    {
      struct pwm_model_s m;
      struct bcm2711_pwm_s c = {0};
      struct bcm2711_pwm_ops_s ops;
      pwm_setup(&m);
      if (v == 0) m.control |= 1;
      if (v == 1) m.control |= 0x100;
      if (v == 2) m.control |= 0x80000000u;
      if (v == 3) m.control |= 0x40;
      if (v == 4) m.dmac |= 0x80000000u;
      if (v == 5) m.dmac |= 0x10000u;
      if (v == 6) m.status_flags |= 0x4;
      if (v == 7) m.status_flags |= 0x8;
      if (v == 8) m.status_flags |= 0x10;
      if (v == 9) m.status_flags |= 0x20;
      if (v == 10) m.status_flags |= 0x100;
      if (v == 11) m.status_flags |= 0x800;
      if (v == 12) m.status_flags |= 0x1;
      if (v == 13) m.range[0] = 1;
      if (v == 14) m.range[1] = 0;
      if (v == 15) m.fail_at = 1;
      ops = pwm_ops(&m);
      if (v == 16) ops.read = NULL;
      int ret = v == 16 ? bcm2711_pwm_initialize(&c, &ops, 100000000) :
                          bcm2711_pwm_initialize_ceiling(&c, &ops, 100000000);
      assert(ret < 0 && c.identity == NULL && m.writes == 0);
      cases++;
    }
  /* A stopped channel with serial/FIFO selection is still preserved/restored. */
  struct pwm_model_s m;
  struct bcm2711_pwm_s c = {0};
  pwm_setup(&m);
  m.control = 0x2020; /* static FIFO bits, both PWEN clear */
  m.original_control = m.control;
  initialize(&m, &c, false);
  struct bcm2711_pwm_config_s cfg =
    {{{10, 3, false, false, false}, {20, 7, false, true, true}}};
  assert(!bcm2711_pwm_apply(&c, &cfg));
  assert(!bcm2711_pwm_restore(&c));
  assert(m.control == 0x2020 && !bcm2711_pwm_uninitialize(&c));
  cases++;
}

static void drift(void)
{
  struct pwm_model_s m;
  struct bcm2711_pwm_s c = {0};
  struct bcm2711_pwm_config_s cfg =
    {{{10, 3, true, false, false}, {20, 7, false, true, false}}};
  pwm_setup(&m); initialize(&m, &c, false);
  unsigned writes = m.writes;
  m.range[0] = 9;
  assert(bcm2711_pwm_apply(&c, &cfg) == -EUCLEAN);
  assert(c.fault && m.writes == writes);
  assert(bcm2711_pwm_apply(&c, &cfg) == -EUCLEAN);
  assert(bcm2711_pwm_uninitialize(&c) == -EUCLEAN);
  assert(!bcm2711_pwm_recover(&c));
  quiescent(&m, &c);
  assert(!bcm2711_pwm_uninitialize(&c));
  cases++;

  pwm_setup(&m); initialize(&m, &c, false);
  assert(!bcm2711_pwm_apply(&c, &cfg));
  m.control ^= 0x10; /* External polarity change. */
  assert(bcm2711_pwm_apply(&c, &cfg) == -EUCLEAN && c.fault);
  assert(!bcm2711_pwm_recover(&c));
  quiescent(&m, &c);
  assert(!bcm2711_pwm_uninitialize(&c));
  cases++;
}

static unsigned int faults(void)
{
  struct pwm_model_s base;
  struct bcm2711_pwm_s c;
  struct bcm2711_pwm_config_s cfg =
    {{{10, 3, true, true, false}, {20, 7, true, false, true}}};
  unsigned int init_ops, apply_ops, restore_ops;
  unsigned int mode, n, total = 0;
  pwm_setup(&base); memset(&c, 0, sizeof(c)); initialize(&base, &c, false);
  init_ops = base.operations;
  assert(!bcm2711_pwm_uninitialize(&c));

  pwm_setup(&base); memset(&c, 0, sizeof(c)); initialize(&base, &c, false);
  base.operations = 0;
  assert(!bcm2711_pwm_apply(&c, &cfg));
  apply_ops = base.operations;
  base.operations = 0;
  assert(!bcm2711_pwm_restore(&c));
  restore_ops = base.operations;
  assert(!bcm2711_pwm_uninitialize(&c));

  for (n = 1; n <= init_ops; n++)
    {
      struct pwm_model_s m; pwm_setup(&m); memset(&c, 0, sizeof(c));
      m.fail_at = n;
      struct bcm2711_pwm_ops_s ops = pwm_ops(&m);
      assert(bcm2711_pwm_initialize(&c, &ops, 100000000) == -EIO);
      assert(c.identity == NULL && m.writes == 0);
      total++;
    }

  for (mode = 0; mode < 4; mode++)
    for (n = 1; n <= apply_ops; n++)
      {
        struct pwm_model_s m; pwm_setup(&m); memset(&c, 0, sizeof(c));
        initialize(&m, &c, false);
        m.operations = 0;
        m.fail_at = mode == 2 ? 0 : n;
        m.effect = mode != 0;
        m.persistent = mode == 3;
        m.drop_at = mode == 2 ? n : 0;
        int ret = bcm2711_pwm_apply(&c, &cfg);
        if (ret == 0)
          {
            assert(mode == 2 && m.control == 0x911 &&
                   m.range[0] == 10 && m.data[0] == 3 &&
                   m.range[1] == 20 && m.data[1] == 7);
          }
        else
          {
            assert(ret < 0);
            if (c.fault)
              {
                assert(m.persistent);
                assert(bcm2711_pwm_apply(&c, &cfg) == -EUCLEAN);
                m.fail_at = m.drop_at = 0; m.persistent = false;
                assert(!bcm2711_pwm_recover(&c));
              }
            else
              {
                m.fail_at = m.drop_at = 0; m.persistent = false;
              }
            quiescent(&m, &c);
            assert(!bcm2711_pwm_restore(&c));
            m.fail_at = 0;
          }
        m.fail_at = m.drop_at = 0; m.persistent = false; m.effect = false;
        if (ret == 0)
          {
            assert(!bcm2711_pwm_restore(&c));
          }
        quiescent(&m, &c);
        assert(!bcm2711_pwm_uninitialize(&c));
        total++;
      }

  for (n = 1; n <= restore_ops; n++)
    {
      struct pwm_model_s m; pwm_setup(&m); memset(&c, 0, sizeof(c));
      initialize(&m, &c, false);
      assert(!bcm2711_pwm_apply(&c, &cfg));
      m.operations = 0;
      m.fail_at = n;
      m.effect = true;
      assert(bcm2711_pwm_restore(&c) == -EUCLEAN && c.fault);
      m.fail_at = 0; m.effect = false;
      assert(!bcm2711_pwm_recover(&c));
      quiescent(&m, &c);
      assert(!bcm2711_pwm_uninitialize(&c));
      total++;
    }
  return total;
}

int main(void)
{
  normal(); invalid(); admission(); drift();
  unsigned int fault_cases = faults();
  printf("BCM2711 PWM core passed: %u scenario groups, %u MMIO fault cases, "
         "two channels, direct-data PWM, polarity/idle, fixed/ceiling clock, "
         "snapshot verification and retained recovery.\n", cases, fault_cases);
  return 0;
}
