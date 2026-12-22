/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/gpu/bcm2711_v3d_cache.h"

#define CORE_BASE             ((uintptr_t)0x00200000u)
#define V3D_CTL_SLCACTL       0x024u
#define V3D_CTL_L2TCACTL      0x030u
#define L2T_BUSY              UINT32_C(0x101)
#define L2T_FLUSH             UINT32_C(0x1)
#define SLC_ALL               UINT32_C(0x0f0f0f0f)

struct fake_cache_s
{
  uint32_t l2t;
  uint32_t slice;
  unsigned int action_delay;
  unsigned int busy_remaining;
  unsigned int read_calls;
  unsigned int write_calls;
  unsigned int delay_calls;
  uint32_t write_offset[8];
  uint32_t write_value[8];
  int fail_read_index;
  int fail_write_index;
  bool always_busy;
  bool in_irq;
};

static struct fake_cache_s *g_fake;

bool up_interrupt_context(void)
{
  return g_fake != NULL && g_fake->in_irq;
}

static int fake_read32(void *context, uintptr_t address, uint32_t *value)
{
  struct fake_cache_s *fake = context;
  unsigned int index = fake->read_calls++;

  assert(fake == g_fake && value != NULL);
  if ((int)index == fake->fail_read_index)
    {
      return -EIO;
    }
  if (address != CORE_BASE + V3D_CTL_L2TCACTL)
    {
      return -EINVAL;
    }
  if (fake->always_busy)
    {
      fake->l2t |= L2T_BUSY;
    }
  else if (fake->busy_remaining != 0)
    {
      if (--fake->busy_remaining == 0)
        {
          fake->l2t &= ~L2T_BUSY;
        }
    }
  *value = fake->l2t;
  return 0;
}

static int fake_write32(void *context, uintptr_t address, uint32_t value)
{
  struct fake_cache_s *fake = context;
  unsigned int index = fake->write_calls++;

  assert(fake == g_fake);
  if (index < 8)
    {
      fake->write_offset[index] = (uint32_t)(address - CORE_BASE);
      fake->write_value[index] = value;
    }
  if ((int)index == fake->fail_write_index)
    {
      return -EIO;
    }
  if (address == CORE_BASE + V3D_CTL_L2TCACTL)
    {
      fake->l2t = value;
      fake->busy_remaining = fake->action_delay;
      if (fake->always_busy)
        {
          fake->l2t |= L2T_BUSY;
        }
    }
  else if (address == CORE_BASE + V3D_CTL_SLCACTL)
    {
      fake->slice = value;
    }
  else
    {
      return -EINVAL;
    }
  return 0;
}

static void fake_delay(void *context, unsigned int microseconds)
{
  assert(context == g_fake && microseconds == 1u);
  g_fake->delay_calls++;
}

static const struct bcm2711_v3d_cache_ops_s g_ops =
{
  .read32 = fake_read32,
  .write32 = fake_write32,
  .delay_us = fake_delay
};

static void reset_fake(struct fake_cache_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->fail_read_index = -1;
  fake->fail_write_index = -1;
  g_fake = fake;
}

static int init_cache(struct bcm2711_v3d_cache_s *session,
                      struct fake_cache_s *fake)
{
  reset_fake(fake);
  memset(session, 0, sizeof(*session));
  return bcm2711_v3d_cache_initialize(session, &g_ops, fake, CORE_BASE);
}

static void test_initialize_and_context(void)
{
  struct bcm2711_v3d_cache_ops_s ops;
  struct bcm2711_v3d_cache_s session;
  struct fake_cache_s fake;
  unsigned int index;

  reset_fake(&fake);
  memset(&session, 0, sizeof(session));
  assert(bcm2711_v3d_cache_initialize(NULL, &g_ops, &fake, CORE_BASE) ==
         -EINVAL);
  assert(bcm2711_v3d_cache_initialize(&session, NULL, &fake, CORE_BASE) ==
         -EINVAL);
  for (index = 0; index < 3; index++)
    {
      ops = g_ops;
      if (index == 0)
        {
          ops.read32 = NULL;
        }
      else if (index == 1)
        {
          ops.write32 = NULL;
        }
      else
        {
          ops.delay_us = NULL;
        }
      assert(bcm2711_v3d_cache_initialize(&session, &ops, &fake,
                                          CORE_BASE) == -EINVAL);
    }
  assert(bcm2711_v3d_cache_initialize(&session, &g_ops, &fake, 0) ==
         -EINVAL);
  assert(bcm2711_v3d_cache_initialize(&session, &g_ops, &fake,
                                      CORE_BASE + 2) == -EINVAL);
  assert(bcm2711_v3d_cache_initialize(&session, &g_ops, &fake,
                                      UINTPTR_MAX - 0x30u) == -EINVAL);
  assert(fake.read_calls == 0 && fake.write_calls == 0);

  reset_fake(&fake);
  fake.l2t = L2T_BUSY;
  assert(bcm2711_v3d_cache_initialize(&session, &g_ops, &fake,
                                      CORE_BASE) == -EBUSY);
  assert(session.identity == NULL);

  reset_fake(&fake);
  fake.fail_read_index = 0;
  assert(bcm2711_v3d_cache_initialize(&session, &g_ops, &fake,
                                      CORE_BASE) == -EIO);
  assert(session.identity == NULL);

  assert(init_cache(&session, &fake) == 0);
  assert(session.ready && !session.active && !session.fault &&
         fake.read_calls == 1 && fake.write_calls == 0);
  assert(bcm2711_v3d_cache_initialize(&session, &g_ops, &fake,
                                      CORE_BASE) == -EBUSY);
  fake.in_irq = true;
  assert(bcm2711_v3d_cache_start(&session) == -EPERM);
  assert(bcm2711_v3d_cache_invalidate(&session) == -EPERM);
  assert(bcm2711_v3d_cache_clean(&session) == -EPERM);
  assert(bcm2711_v3d_cache_close(&session) == -EPERM);
  assert(bcm2711_v3d_cache_recover_close(&session) == -EPERM);
  fake.in_irq = false;
  assert(bcm2711_v3d_cache_invalidate(&session) == -EINVAL);
  assert(bcm2711_v3d_cache_clean(&session) == -EINVAL);
  assert(bcm2711_v3d_cache_close(&session) == 0 &&
         session.identity == NULL);
  assert(bcm2711_v3d_cache_start(&session) == -ENODEV);
  assert(bcm2711_v3d_cache_invalidate(&session) == -ENODEV);
  assert(bcm2711_v3d_cache_clean(&session) == -ENODEV);
  assert(bcm2711_v3d_cache_close(NULL) == -ENODEV);
}

static void test_invalidate_and_drain(void)
{
  struct bcm2711_v3d_cache_s session;
  struct fake_cache_s fake;

  assert(init_cache(&session, &fake) == 0);
  assert(bcm2711_v3d_cache_start(&session) == 0 && session.active);
  assert(bcm2711_v3d_cache_start(&session) == -EBUSY);
  fake.write_calls = 0;
  fake.action_delay = 3;
  assert(bcm2711_v3d_cache_invalidate(&session) == 0);
  assert(session.invalidations == 1 &&
         fake.write_calls == 2 &&
         fake.write_offset[0] == V3D_CTL_L2TCACTL &&
         fake.write_value[0] == L2T_FLUSH &&
         fake.write_offset[1] == V3D_CTL_SLCACTL &&
         fake.write_value[1] == SLC_ALL &&
         (fake.l2t & L2T_BUSY) != 0 && fake.delay_calls == 0);

  /* A second invalidation waits for the triggered flush before retriggering. */
  fake.write_calls = 0;
  assert(bcm2711_v3d_cache_invalidate(&session) == 0);
  assert(session.invalidations == 2 && fake.delay_calls == 2 &&
         fake.write_calls == 2 &&
         fake.write_offset[0] == V3D_CTL_L2TCACTL &&
         fake.write_offset[1] == V3D_CTL_SLCACTL);

  /* Close drains the last asynchronous flush. */
  assert(bcm2711_v3d_cache_close(&session) == 0 &&
         session.identity == NULL && fake.delay_calls == 4);
  assert(fake.slice == SLC_ALL);
  assert(bcm2711_v3d_cache_close(&session) == -ENODEV);
}

static void test_failures_and_recovery(void)
{
  struct bcm2711_v3d_cache_s session;
  struct fake_cache_s fake;
  unsigned int writes;

  assert(init_cache(&session, &fake) == 0);
  assert(bcm2711_v3d_cache_start(&session) == 0);
  fake.write_calls = 0;
  fake.fail_write_index = 0;
  assert(bcm2711_v3d_cache_invalidate(&session) == -EIO);
  assert(session.fault && session.last_error == -EIO &&
         fake.write_calls == 1);
  assert(bcm2711_v3d_cache_invalidate(&session) == -EUCLEAN);
  assert(bcm2711_v3d_cache_close(&session) == -EUCLEAN);
  fake.fail_write_index = -1;
  writes = fake.write_calls;
  assert(bcm2711_v3d_cache_recover_close(&session) == 0 &&
         session.identity == NULL && fake.write_calls == writes);

  assert(init_cache(&session, &fake) == 0);
  assert(bcm2711_v3d_cache_start(&session) == 0);
  fake.write_calls = 0;
  fake.action_delay = 2;
  fake.fail_write_index = 1;
  assert(bcm2711_v3d_cache_invalidate(&session) == -EIO && session.fault);
  assert(fake.write_calls == 2 && (fake.l2t & L2T_BUSY) != 0);
  fake.fail_write_index = -1;
  assert(bcm2711_v3d_cache_recover_close(&session) == 0 &&
         session.identity == NULL && fake.delay_calls == 1);

  assert(init_cache(&session, &fake) == 0);
  assert(bcm2711_v3d_cache_start(&session) == 0);
  fake.fail_read_index = 1;
  assert(bcm2711_v3d_cache_invalidate(&session) == -EIO && session.fault);
  fake.fail_read_index = -1;
  assert(bcm2711_v3d_cache_recover_close(&session) == 0);

  assert(init_cache(&session, &fake) == 0);
  assert(bcm2711_v3d_cache_start(&session) == 0);
  fake.always_busy = true;
  assert(bcm2711_v3d_cache_invalidate(&session) == -ETIMEDOUT &&
         session.fault && fake.delay_calls == 999);
  assert(bcm2711_v3d_cache_recover_close(&session) == -ETIMEDOUT &&
         session.fault && fake.delay_calls == 1998);
  fake.always_busy = false;
  fake.l2t = 0;
  assert(bcm2711_v3d_cache_recover_close(&session) == 0 &&
         session.identity == NULL);

  assert(init_cache(&session, &fake) == 0);
  assert(bcm2711_v3d_cache_start(&session) == 0);
  fake.action_delay = 2;
  assert(bcm2711_v3d_cache_invalidate(&session) == 0);
  fake.always_busy = true;
  assert(bcm2711_v3d_cache_close(&session) == -ETIMEDOUT &&
         session.fault && session.last_error == -ETIMEDOUT);
  fake.always_busy = false;
  fake.l2t &= ~L2T_BUSY;
  assert(bcm2711_v3d_cache_recover_close(&session) == 0 &&
         session.identity == NULL);
}

static void test_clean(void)
{
  struct bcm2711_v3d_cache_s session;
  struct fake_cache_s fake;

  assert(init_cache(&session, &fake) == 0);
  assert(bcm2711_v3d_cache_start(&session) == 0);
  fake.write_calls = 0;
  fake.action_delay = 2;
  fake.slice = 0x12345678u;
  assert(bcm2711_v3d_cache_clean(&session) == 0);
  assert(session.cleans == 1 && session.invalidations == 0 &&
         fake.write_calls == 2 &&
         fake.write_offset[0] == V3D_CTL_L2TCACTL &&
         fake.write_value[0] == UINT32_C(0x100) &&
         fake.write_offset[1] == V3D_CTL_L2TCACTL &&
         fake.write_value[1] == UINT32_C(0x5) &&
         fake.delay_calls == 2 && fake.slice == 0x12345678u);
  assert(bcm2711_v3d_cache_close(&session) == 0 &&
         session.identity == NULL);

  assert(init_cache(&session, &fake) == 0);
  assert(bcm2711_v3d_cache_start(&session) == 0);
  fake.write_calls = 0;
  fake.action_delay = 2;
  fake.fail_write_index = 1;
  assert(bcm2711_v3d_cache_clean(&session) == -EIO && session.fault);
  assert(fake.write_calls == 2 && fake.l2t == 0);
  fake.fail_write_index = -1;
  assert(bcm2711_v3d_cache_recover_close(&session) == 0);
}

int main(void)
{
  test_initialize_and_context();
  test_invalidate_and_drain();
  test_failures_and_recovery();
  test_clean();
  return 0;
}
