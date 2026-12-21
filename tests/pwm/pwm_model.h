/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include "drivers/pwm/bcm2711_pwm.h"

struct pwm_model_s
{
  uint32_t control, original_control;
  uint32_t dmac, original_dmac;
  uint32_t range[2], original_range[2];
  uint32_t data[2], original_data[2];
  uint32_t status_flags;
  unsigned int operations, writes, barriers;
  unsigned int fail_at, drop_at, positive_at;
  unsigned int events[128], event_count;
  bool effect, persistent, injected;
  bool reenter, reentered;
  struct bcm2711_pwm_s *controller;
};

static bool pwm_step(struct pwm_model_s *m)
{
  m->operations++;
  assert(m->operations < 1000000);
  if (m->reenter && !m->reentered)
    {
      m->reentered = true;
      struct bcm2711_pwm_config_s cfg =
        {{{10, 3, true, false, false}, {20, 7, true, false, false}}};
      assert(bcm2711_pwm_apply(m->controller, &cfg) == -EBUSY);
      assert(bcm2711_pwm_restore(m->controller) == -EBUSY);
      assert(bcm2711_pwm_recover(m->controller) == -EBUSY);
      assert(bcm2711_pwm_uninitialize(m->controller) == -EBUSY);
    }
  bool bad = m->fail_at && (m->operations == m->fail_at ||
                              (m->persistent && m->operations >= m->fail_at));
  if (bad)
    {
      m->injected = true;
    }
  return bad;
}

static int pwm_read(void *arg, unsigned int offset, uint32_t *value)
{
  struct pwm_model_s *m = arg;
  assert(offset == 0x00 || offset == 0x04 || offset == 0x08 ||
         offset == 0x10 || offset == 0x14 || offset == 0x20 || offset == 0x24);
  if (pwm_step(m))
    {
      return -EIO;
    }
  if (offset == 0x00)
    {
      *value = m->control;
    }
  else if (offset == 0x04)
    {
      uint32_t active = (m->control & 1u ? 0x200u : 0u) |
                        (m->control & 0x100u ? 0x400u : 0u);
      *value = active | m->status_flags | 0x2u; /* FIFO empty */
    }
  else if (offset == 0x08)
    {
      *value = m->dmac;
    }
  else if (offset == 0x10)
    {
      *value = m->range[0];
    }
  else if (offset == 0x14)
    {
      *value = m->data[0];
    }
  else if (offset == 0x20)
    {
      *value = m->range[1];
    }
  else
    {
      *value = m->data[1];
    }
  return m->operations == m->positive_at ? 1 : 0;
}

static int pwm_write(void *arg, unsigned int offset, uint32_t value)
{
  struct pwm_model_s *m = arg;
  assert(offset == 0x00 || offset == 0x08 || offset == 0x10 ||
         offset == 0x14 || offset == 0x20 || offset == 0x24);
  bool bad = pwm_step(m);
  m->writes++;
  if (m->event_count < 128)
    {
      m->events[m->event_count++] = offset;
    }
  if (m->operations == m->drop_at || (bad && !m->effect))
    {
      return bad ? -EIO : 0;
    }
  if (offset == 0x00)
    {
      m->control = value & ~0x40u; /* CLRF is always read as zero. */
      assert(!(m->control & ~0xffffu));
    }
  else if (offset == 0x08)
    {
      assert(!(m->control & 0x0101u));
      m->dmac = value;
    }
  else if (offset == 0x10)
    {
      assert(!(m->control & 0x0101u));
      m->range[0] = value;
    }
  else if (offset == 0x14)
    {
      assert(!(m->control & 0x0101u));
      m->data[0] = value;
    }
  else if (offset == 0x20)
    {
      assert(!(m->control & 0x0101u));
      m->range[1] = value;
    }
  else
    {
      assert(!(m->control & 0x0101u));
      m->data[1] = value;
    }
  return bad ? -EIO : m->operations == m->positive_at ? 1 : 0;
}

static void pwm_barrier(void *arg)
{
  struct pwm_model_s *m = arg;
  m->barriers++;
}

static void pwm_setup(struct pwm_model_s *m)
{
  memset(m, 0, sizeof(*m));
  m->control = 0;
  m->dmac = 0x707;
  m->range[0] = 32;
  m->range[1] = 32;
  m->original_control = m->control;
  m->original_dmac = m->dmac;
  m->original_range[0] = m->original_range[1] = 32;
  m->status_flags = 0;
}

static inline struct bcm2711_pwm_ops_s pwm_ops(struct pwm_model_s *m)
{
  return (struct bcm2711_pwm_ops_s){pwm_read, pwm_write, pwm_barrier, m};
}
