/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/gpu/bcm2711_v3d_irq.h"

#define HUB_BASE        ((uintptr_t)0x00100000u)
#define CORE_BASE       ((uintptr_t)0x00200000u)
#define V3D_INT_STS     0x50u
#define V3D_INT_SET     0x54u
#define V3D_INT_CLR     0x58u
#define V3D_INT_MSK_SET 0x60u
#define V3D_INT_MSK_CLR 0x64u
#define MAX_EVENTS      128u

enum event_e
{
  EVENT_ATTACH,
  EVENT_ENABLE,
  EVENT_DISABLE,
  EVENT_DETACH,
  EVENT_HUB_STATUS_SET,
  EVENT_CORE_STATUS_SET,
  EVENT_HUB_STATUS_CLR,
  EVENT_CORE_STATUS_CLR,
  EVENT_HUB_MASK_SET,
  EVENT_CORE_MASK_SET,
  EVENT_HUB_MASK_CLR,
  EVENT_CORE_MASK_CLR
};

struct fake_irq_s
{
  uint32_t hub_status;
  uint32_t core_status;
  uint32_t hub_mask;
  uint32_t core_mask;
  xcpt_t handler;
  void *argument;
  bool attached;
  bool enabled;
  bool in_irq;
  int attach_ret;
  int enable_ret;
  int disable_ret;
  int detach_ret;
  int fail_read_index;
  int fail_write_index;
  int silent_write_index;
  unsigned int read_calls;
  unsigned int write_calls;
  unsigned int events_count;
  enum event_e events[MAX_EVENTS];
};

static struct fake_irq_s *g_fake;

bool up_interrupt_context(void)
{
  return g_fake != NULL && g_fake->in_irq;
}

static void add_event(enum event_e event)
{
  assert(g_fake->events_count < MAX_EVENTS);
  g_fake->events[g_fake->events_count++] = event;
}

static int fake_read32(void *context, uintptr_t address, uint32_t *value)
{
  struct fake_irq_s *fake = context;
  unsigned int index = fake->read_calls++;

  assert(fake == g_fake && value != NULL);
  if ((int)index == fake->fail_read_index)
    {
      return -EIO;
    }
  if (address == HUB_BASE + V3D_INT_STS)
    {
      *value = fake->hub_status;
    }
  else if (address == CORE_BASE + V3D_INT_STS)
    {
      *value = fake->core_status;
    }
  else
    {
      return -EINVAL;
    }
  return 0;
}

static int fake_write32(void *context, uintptr_t address, uint32_t value)
{
  struct fake_irq_s *fake = context;
  unsigned int index = fake->write_calls++;

  assert(fake == g_fake);
  if ((int)index == fake->fail_write_index)
    {
      return -EIO;
    }
  if ((int)index == fake->silent_write_index)
    {
      return 0;
    }

  if (address == HUB_BASE + V3D_INT_SET)
    {
      add_event(EVENT_HUB_STATUS_SET);
      fake->hub_status |= value;
    }
  else if (address == CORE_BASE + V3D_INT_SET)
    {
      add_event(EVENT_CORE_STATUS_SET);
      fake->core_status |= value;
    }
  else if (address == HUB_BASE + V3D_INT_CLR)
    {
      add_event(EVENT_HUB_STATUS_CLR);
      fake->hub_status &= ~value;
    }
  else if (address == CORE_BASE + V3D_INT_CLR)
    {
      add_event(EVENT_CORE_STATUS_CLR);
      fake->core_status &= ~value;
    }
  else if (address == HUB_BASE + V3D_INT_MSK_SET)
    {
      add_event(EVENT_HUB_MASK_SET);
      fake->hub_mask |= value;
    }
  else if (address == CORE_BASE + V3D_INT_MSK_SET)
    {
      add_event(EVENT_CORE_MASK_SET);
      fake->core_mask |= value;
    }
  else if (address == HUB_BASE + V3D_INT_MSK_CLR)
    {
      add_event(EVENT_HUB_MASK_CLR);
      fake->hub_mask &= ~value;
    }
  else if (address == CORE_BASE + V3D_INT_MSK_CLR)
    {
      add_event(EVENT_CORE_MASK_CLR);
      fake->core_mask &= ~value;
    }
  else
    {
      return -EINVAL;
    }
  return 0;
}

static int fake_attach(void *context, unsigned int irq, xcpt_t handler,
                       void *argument)
{
  struct fake_irq_s *fake = context;

  assert(fake == g_fake && irq == BCM2711_V3D_IRQ_NUMBER &&
         handler != NULL && argument != NULL);
  add_event(EVENT_ATTACH);
  if (fake->attach_ret != 0)
    {
      return fake->attach_ret;
    }
  assert(!fake->attached);
  fake->attached = true;
  fake->handler = handler;
  fake->argument = argument;
  return 0;
}

static int fake_detach(void *context, unsigned int irq, xcpt_t handler,
                       void *argument)
{
  struct fake_irq_s *fake = context;

  assert(fake == g_fake && irq == BCM2711_V3D_IRQ_NUMBER);
  add_event(EVENT_DETACH);
  if (fake->detach_ret != 0)
    {
      return fake->detach_ret;
    }
  assert(fake->attached && !fake->enabled && fake->handler == handler &&
         fake->argument == argument);
  fake->attached = false;
  fake->handler = NULL;
  fake->argument = NULL;
  return 0;
}

static int fake_enable(void *context, unsigned int irq)
{
  struct fake_irq_s *fake = context;

  assert(fake == g_fake && irq == BCM2711_V3D_IRQ_NUMBER);
  add_event(EVENT_ENABLE);
  if (fake->enable_ret != 0)
    {
      return fake->enable_ret;
    }
  assert(fake->attached);
  fake->enabled = true;
  return 0;
}

static int fake_disable(void *context, unsigned int irq)
{
  struct fake_irq_s *fake = context;

  assert(fake == g_fake && irq == BCM2711_V3D_IRQ_NUMBER);
  add_event(EVENT_DISABLE);
  if (fake->disable_ret != 0)
    {
      return fake->disable_ret;
    }
  fake->enabled = false;
  return 0;
}

static const struct bcm2711_v3d_irq_ops_s g_ops =
{
  .read32 = fake_read32,
  .write32 = fake_write32,
  .attach = fake_attach,
  .detach = fake_detach,
  .enable = fake_enable,
  .disable = fake_disable
};

static void reset_fake(struct fake_irq_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->fail_read_index = -1;
  fake->fail_write_index = -1;
  fake->silent_write_index = -1;
  g_fake = fake;
}

static int init_irq(struct bcm2711_v3d_irq_s *session,
                    struct fake_irq_s *fake)
{
  reset_fake(fake);
  memset(session, 0, sizeof(*session));
  return bcm2711_v3d_irq_initialize(session, &g_ops, fake, HUB_BASE,
                                    CORE_BASE, BCM2711_V3D_IRQ_NUMBER);
}

static int invoke(struct fake_irq_s *fake)
{
  assert(fake->attached && fake->handler != NULL);
  fake->in_irq = true;
  int ret = fake->handler(BCM2711_V3D_IRQ_NUMBER, NULL, fake->argument);
  fake->in_irq = false;
  return ret;
}

static void test_callbacks(void)
{
  struct bcm2711_v3d_irq_ops_s ops;
  struct bcm2711_v3d_irq_s session;
  struct fake_irq_s fake;

  reset_fake(&fake);
  memset(&session, 0, sizeof(session));
  assert(bcm2711_v3d_irq_initialize(NULL, &g_ops, &fake, HUB_BASE,
                                    CORE_BASE, BCM2711_V3D_IRQ_NUMBER) ==
         -EINVAL);
  assert(bcm2711_v3d_irq_initialize(&session, NULL, &fake, HUB_BASE,
                                    CORE_BASE, BCM2711_V3D_IRQ_NUMBER) ==
         -EINVAL);
  for (unsigned int index = 0; index < 6; index++)
    {
      ops = g_ops;
      switch (index)
        {
          case 0: ops.read32 = NULL; break;
          case 1: ops.write32 = NULL; break;
          case 2: ops.attach = NULL; break;
          case 3: ops.detach = NULL; break;
          case 4: ops.enable = NULL; break;
          default: ops.disable = NULL; break;
        }
      assert(bcm2711_v3d_irq_initialize(&session, &ops, &fake, HUB_BASE,
                                        CORE_BASE,
                                        BCM2711_V3D_IRQ_NUMBER) == -EINVAL);
    }
  assert(bcm2711_v3d_irq_initialize(&session, &g_ops, &fake, 0,
                                    CORE_BASE, BCM2711_V3D_IRQ_NUMBER) ==
         -EINVAL);
  assert(bcm2711_v3d_irq_initialize(&session, &g_ops, &fake, HUB_BASE,
                                    HUB_BASE, BCM2711_V3D_IRQ_NUMBER) ==
         -EINVAL);
  assert(bcm2711_v3d_irq_initialize(&session, &g_ops, &fake, HUB_BASE,
                                    CORE_BASE, 105) == -EINVAL);
  assert(bcm2711_v3d_irq_initialize(&session, &g_ops, &fake,
                                    HUB_BASE + 2, CORE_BASE,
                                    BCM2711_V3D_IRQ_NUMBER) == -EINVAL);
  assert(fake.read_calls == 0 && fake.write_calls == 0 &&
         fake.events_count == 0);
}

int main(void)
{
  struct bcm2711_v3d_irq_s session;
  struct bcm2711_v3d_irq_s copy;
  struct fake_irq_s fake;

  test_callbacks();

  assert(init_irq(&session, &fake) == 0);
  assert(session.ready && !session.attached && !session.active &&
         !session.fault && fake.read_calls == 0 &&
         fake.write_calls == 0 && fake.events_count == 0);
  assert(bcm2711_v3d_irq_initialize(&session, &g_ops, &fake, HUB_BASE,
                                    CORE_BASE, BCM2711_V3D_IRQ_NUMBER) ==
         -EBUSY);

  fake.hub_status = UINT32_MAX;
  fake.core_status = UINT32_MAX;
  assert(bcm2711_v3d_irq_start(&session) == 0);
  assert(session.active && session.attached && fake.attached &&
         fake.enabled && fake.handler != NULL &&
         fake.events[0] == EVENT_ATTACH &&
         fake.events[fake.events_count - 1] == EVENT_ENABLE);
  assert(fake.core_mask == ~BCM2711_V3D_CORE_IRQ_OWNED &&
         fake.hub_mask == ~BCM2711_V3D_HUB_IRQ_OWNED &&
         fake.core_status == ~BCM2711_V3D_CORE_IRQ_OWNED &&
         fake.hub_status == ~BCM2711_V3D_HUB_IRQ_OWNED);
  assert(bcm2711_v3d_irq_start(&session) == -EBUSY);

  /* Handler acknowledges only the owned bits observed in each status. */
  fake.core_status = 0x800000b0u;
  fake.hub_status = 0x8000000du;
  assert(invoke(&fake) == 0);
  assert(session.dispatches == 1 && session.errors == 0 &&
         session.core_seen == 0xa0u && session.hub_seen == 0x08u &&
         (fake.core_status & BCM2711_V3D_CORE_IRQ_OWNED) == 0 &&
         (fake.hub_status & BCM2711_V3D_HUB_IRQ_OWNED) == 0 &&
         (fake.core_status & 0x80000000u) != 0 &&
         (fake.hub_status & 0x80000000u) != 0);
  assert(bcm2711_v3d_irq_take_core(&session, 0x20u) == 0x20u &&
         session.core_seen == 0x80u);
  assert(bcm2711_v3d_irq_peek_core(&session, 0x80u) == 0x80u &&
         session.core_seen == 0x80u);
  assert(bcm2711_v3d_irq_take_hub(&session, 0x08u) == 0x08u &&
         session.hub_seen == 0u);
  assert(bcm2711_v3d_irq_peek_hub(&session, UINT32_MAX) == 0u);
  assert(bcm2711_v3d_irq_take_core(NULL, UINT32_MAX) == 0u &&
         bcm2711_v3d_irq_take_hub(NULL, UINT32_MAX) == 0u);

  /* Software trigger writes INT_SET with only the requested owned bits. */
  fake.core_status = 0;
  fake.hub_status = 0;
  assert(bcm2711_v3d_irq_raise(&session, 0x01u, 0x02u) == 0 &&
         fake.core_status == 0x01u && fake.hub_status == 0x02u);
  assert(invoke(&fake) == 0 && session.dispatches == 2 &&
         (session.core_seen & 0x01u) != 0 &&
         (session.hub_seen & 0x02u) != 0);
  assert(bcm2711_v3d_irq_raise(&session, 0, 0) == -EINVAL);
  assert(bcm2711_v3d_irq_raise(&session, 0x08u, 0) == -EINVAL);
  assert(bcm2711_v3d_irq_raise(&session, 0, 0x40u) == -EINVAL);

  /* Spurious activation latches FAULT, disables GIC, and leaves unowned
   * pending bits untouched. */
  fake.core_status = 0x08u;
  fake.hub_status = 0x01u;
  assert(invoke(&fake) == -ENOENT && session.fault &&
         session.last_error == -ENOENT && !fake.enabled);
  assert(fake.core_status == 0x08u && fake.hub_status == 0x01u);
  assert(bcm2711_v3d_irq_close(&session) == -EUCLEAN);
  assert(bcm2711_v3d_irq_restore(&session) == -EUCLEAN);
  assert(bcm2711_v3d_irq_start(&session) == -EUCLEAN);
  assert(bcm2711_v3d_irq_raise(&session, 1, 0) == -EUCLEAN);
  assert(bcm2711_v3d_irq_recover_close(&session) == 0 &&
         session.identity == NULL && !fake.attached && !fake.enabled);

  /* Attach failure occurs before any MMIO change and is retryable. */
  assert(init_irq(&session, &fake) == 0);
  fake.attach_ret = -EBUSY;
  assert(bcm2711_v3d_irq_start(&session) == -EBUSY && !session.fault);
  assert(fake.write_calls == 0 && !fake.attached);
  fake.attach_ret = 0;
  assert(bcm2711_v3d_irq_start(&session) == 0);
  assert(bcm2711_v3d_irq_close(&session) == 0);

  /* Enable failure after masking latches FAULT and can be recovered. */
  assert(init_irq(&session, &fake) == 0);
  fake.enable_ret = -EIO;
  assert(bcm2711_v3d_irq_start(&session) == -EIO && session.fault &&
         session.attached && !fake.enabled);
  fake.enable_ret = 0;
  assert(bcm2711_v3d_irq_recover_close(&session) == 0 &&
         !fake.attached && !fake.enabled);

  /* Each MMIO write in start clears/masks and can be recovered after fixing. */
  for (unsigned int index = 0; index < 6; index++)
    {
      assert(init_irq(&session, &fake) == 0);
      fake.fail_write_index = (int)index;
      assert(bcm2711_v3d_irq_start(&session) == -EIO && session.fault);
      fake.fail_write_index = -1;
      assert(bcm2711_v3d_irq_recover_close(&session) == 0 &&
             !fake.attached && !fake.enabled);
    }

  /* Silent pending clear is detected by status verification. */
  assert(init_irq(&session, &fake) == 0);
  fake.core_status = 1;
  fake.silent_write_index = 2;
  assert(bcm2711_v3d_irq_start(&session) == -EUCLEAN && session.fault);
  fake.silent_write_index = -1;
  assert(bcm2711_v3d_irq_recover_close(&session) == 0);

  /* Handler read/write errors disable GIC and retain the exclusive owner. */
  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_v3d_irq_start(&session) == 0);
  fake.core_status = 1;
  unsigned int reads_before = fake.read_calls;
  fake.fail_read_index = (int)reads_before;
  assert(invoke(&fake) == -EIO && session.fault && !fake.enabled);
  fake.fail_read_index = -1;
  assert(bcm2711_v3d_irq_recover_close(&session) == 0);

  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_v3d_irq_start(&session) == 0);
  fake.core_status = 1;
  unsigned int writes_before = fake.write_calls;
  fake.fail_write_index = (int)writes_before;
  assert(invoke(&fake) == -EIO && session.fault && !fake.enabled);
  fake.fail_write_index = -1;
  assert(bcm2711_v3d_irq_recover_close(&session) == 0);

  /* Stop disables GIC first, clears only owned status, then detaches. */
  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_v3d_irq_start(&session) == 0);
  fake.core_status = 0x010000a7u;
  fake.hub_status = 0x0100003au;
  unsigned int events_before = fake.events_count;
  assert(bcm2711_v3d_irq_restore(&session) == 0 &&
         session.ready && !session.active && !session.attached &&
         !fake.attached && !fake.enabled);
  assert(fake.events[events_before] == EVENT_DISABLE &&
         fake.events[fake.events_count - 1] == EVENT_DETACH);
  assert(fake.core_status == 0x01000000u &&
         fake.hub_status == 0x01000000u &&
         fake.core_mask == UINT32_MAX && fake.hub_mask == UINT32_MAX);
  assert(bcm2711_v3d_irq_start(&session) == 0);
  assert(bcm2711_v3d_irq_close(&session) == 0 &&
         session.identity == NULL);

  /* Disable, clear and detach failures retain recovery ownership. */
  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_v3d_irq_start(&session) == 0);
  fake.disable_ret = -EIO;
  assert(bcm2711_v3d_irq_close(&session) == -EIO && session.fault &&
         session.attached && fake.attached);
  fake.disable_ret = 0;
  assert(bcm2711_v3d_irq_recover_close(&session) == 0);

  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_v3d_irq_start(&session) == 0);
  fake.core_status = 1;
  writes_before = fake.write_calls;
  fake.fail_write_index = (int)(writes_before + 3u);
  assert(bcm2711_v3d_irq_close(&session) == -EIO && session.fault);
  fake.fail_write_index = -1;
  assert(bcm2711_v3d_irq_recover_close(&session) == 0);

  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_v3d_irq_start(&session) == 0);
  fake.detach_ret = -EBUSY;
  assert(bcm2711_v3d_irq_close(&session) == -EBUSY && session.fault &&
         session.attached);
  fake.detach_ret = 0;
  assert(bcm2711_v3d_irq_recover_close(&session) == 0);

  /* Task-context operations reject IRQ context; handler itself still runs. */
  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_v3d_irq_start(&session) == 0);
  fake.in_irq = true;
  assert(bcm2711_v3d_irq_start(&session) == -EPERM);
  assert(bcm2711_v3d_irq_restore(&session) == -EPERM);
  assert(bcm2711_v3d_irq_close(&session) == -EPERM);
  assert(bcm2711_v3d_irq_recover_close(&session) == -EPERM);
  assert(bcm2711_v3d_irq_raise(&session, 1, 0) == -EPERM);
  fake.in_irq = false;
  assert(bcm2711_v3d_irq_close(&session) == 0);

  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_v3d_irq_start(&session) == 0);
  copy = session;
  assert(bcm2711_v3d_irq_close(&copy) == -ENODEV);
  fake.handler(105, NULL, fake.argument);
  assert(fake.handler != NULL && session.fault && !fake.enabled);
  assert(bcm2711_v3d_irq_recover_close(&session) == 0);

  return 0;
}
