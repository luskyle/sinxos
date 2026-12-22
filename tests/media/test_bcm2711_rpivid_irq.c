/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_irq.h"

#define INTC_BASE ((uintptr_t)0x00100000u)
#define ACTIVE1_INT (1u << 0)
#define ACTIVE2_INT (1u << 4)
#define ACTIVE_EN ((1u << 2) | (1u << 6))
#define H264_INT (1u << 25)
#define VP9_INT (1u << 29)
#define OWNED_INT (ACTIVE1_INT | ACTIVE2_INT | H264_INT | VP9_INT)
#define PRESERVED_CONFIG UINT32_C(0xcc000022)
#define RESERVED_ZERO UINT32_C(0x000ff800)
#define MAX_EVENTS 64u

enum event_e
{
  EVENT_ATTACH,
  EVENT_ENABLE,
  EVENT_DISABLE,
  EVENT_DETACH
};

struct fake_rpivid_irq_s
{
  uint32_t ictrl;
  xcpt_t handler;
  void *argument;
  bool attached;
  bool enabled;
  int attach_error;
  int enable_error;
  int disable_error;
  int detach_error;
  int fail_read_index;
  int fail_write_index;
  bool reserved_written;
  unsigned int read_calls;
  unsigned int write_calls;
  unsigned int events_count;
  enum event_e events[MAX_EVENTS];
};

static struct fake_rpivid_irq_s *g_fake;

bool up_interrupt_context(void)
{
  return false;
}

static void add_event(enum event_e event)
{
  assert(g_fake->events_count < MAX_EVENTS);
  g_fake->events[g_fake->events_count++] = event;
}

static int fake_read32(void *context, uintptr_t address, uint32_t *value)
{
  struct fake_rpivid_irq_s *fake = context;
  unsigned int index = fake->read_calls++;

  assert(fake == g_fake && value != NULL && address == INTC_BASE);
  if ((int)index == fake->fail_read_index)
    {
      return -EIO;
    }
  *value = fake->ictrl;
  return 0;
}

static int fake_write32(void *context, uintptr_t address, uint32_t value)
{
  struct fake_rpivid_irq_s *fake = context;
  unsigned int index = fake->write_calls++;
  uint32_t latches;

  assert(fake == g_fake && address == INTC_BASE);
  if ((value & RESERVED_ZERO) != 0)
    {
      fake->reserved_written = true;
    }
  if ((int)index == fake->fail_write_index)
    {
      return -EIO;
    }
  latches = fake->ictrl & OWNED_INT;
  fake->ictrl = (value & ~OWNED_INT) | (latches & ~value);
  return 0;
}

static int fake_attach(void *context, unsigned int irq, xcpt_t handler,
                       void *argument)
{
  struct fake_rpivid_irq_s *fake = context;

  assert(fake == g_fake && irq == BCM2711_RPIVID_IRQ && handler != NULL &&
         argument != NULL && !fake->attached);
  add_event(EVENT_ATTACH);
  if (fake->attach_error != 0)
    {
      return fake->attach_error;
    }
  fake->attached = true;
  fake->handler = handler;
  fake->argument = argument;
  return 0;
}

static int fake_detach(void *context, unsigned int irq, xcpt_t handler,
                       void *argument)
{
  struct fake_rpivid_irq_s *fake = context;

  assert(fake == g_fake && irq == BCM2711_RPIVID_IRQ && fake->attached &&
         !fake->enabled && fake->handler == handler &&
         fake->argument == argument);
  add_event(EVENT_DETACH);
  if (fake->detach_error != 0)
    {
      return fake->detach_error;
    }
  fake->attached = false;
  fake->handler = NULL;
  fake->argument = NULL;
  return 0;
}

static int fake_enable(void *context, unsigned int irq)
{
  struct fake_rpivid_irq_s *fake = context;

  assert(fake == g_fake && irq == BCM2711_RPIVID_IRQ && fake->attached);
  add_event(EVENT_ENABLE);
  if (fake->enable_error != 0)
    {
      return fake->enable_error;
    }
  fake->enabled = true;
  return 0;
}

static int fake_disable(void *context, unsigned int irq)
{
  struct fake_rpivid_irq_s *fake = context;

  assert(fake == g_fake && irq == BCM2711_RPIVID_IRQ);
  add_event(EVENT_DISABLE);
  if (fake->disable_error != 0)
    {
      return fake->disable_error;
    }
  fake->enabled = false;
  return 0;
}

static const struct bcm2711_rpivid_irq_ops_s g_ops =
{
  .read32 = fake_read32,
  .write32 = fake_write32,
  .attach = fake_attach,
  .detach = fake_detach,
  .enable = fake_enable,
  .disable = fake_disable
};

static void reset_fake(struct fake_rpivid_irq_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->fail_read_index = -1;
  fake->fail_write_index = -1;
  fake->ictrl = OWNED_INT | PRESERVED_CONFIG;
  g_fake = fake;
}

static int init_irq(struct bcm2711_rpivid_irq_s *session,
                    struct fake_rpivid_irq_s *fake)
{
  reset_fake(fake);
  memset(session, 0, sizeof(*session));
  return bcm2711_rpivid_irq_initialize(session, &g_ops, fake, INTC_BASE,
                                       BCM2711_RPIVID_IRQ);
}

static int invoke(struct fake_rpivid_irq_s *fake)
{
  assert(fake->attached && fake->handler != NULL);
  return fake->handler(BCM2711_RPIVID_IRQ, NULL, fake->argument);
}

int main(void)
{
  struct bcm2711_rpivid_irq_s session;
  struct fake_rpivid_irq_s fake;

  reset_fake(&fake);
  memset(&session, 0, sizeof(session));
  assert(bcm2711_rpivid_irq_initialize(NULL, &g_ops, &fake, INTC_BASE,
                                      BCM2711_RPIVID_IRQ) == -EINVAL);
  assert(bcm2711_rpivid_irq_initialize(&session, NULL, &fake, INTC_BASE,
                                      BCM2711_RPIVID_IRQ) == -EINVAL);
  assert(bcm2711_rpivid_irq_initialize(&session, &g_ops, &fake, 0,
                                      BCM2711_RPIVID_IRQ) == -EINVAL);
  assert(bcm2711_rpivid_irq_initialize(&session, &g_ops, &fake, INTC_BASE,
                                      129) == -EINVAL);
  assert(init_irq(&session, &fake) == 0);
  assert(session.ready && !session.attached && !session.active &&
         session.original_ictrl == (OWNED_INT | PRESERVED_CONFIG) &&
         fake.read_calls == 1 && fake.write_calls == 0);
  assert(bcm2711_rpivid_irq_initialize(&session, &g_ops, &fake, INTC_BASE,
                                       BCM2711_RPIVID_IRQ) == -EBUSY);

  assert(bcm2711_rpivid_irq_start(&session) == 0);
  assert(session.active && session.attached && fake.attached &&
         fake.enabled && fake.events[0] == EVENT_ATTACH &&
         fake.events[fake.events_count - 1] == EVENT_ENABLE &&
         (fake.ictrl & OWNED_INT) == 0 &&
         (fake.ictrl & ACTIVE_EN) == ACTIVE_EN &&
         (fake.ictrl & PRESERVED_CONFIG) == PRESERVED_CONFIG &&
         !fake.reserved_written);
  assert(bcm2711_rpivid_irq_start(&session) == -EBUSY);

  fake.ictrl |= ACTIVE1_INT | ACTIVE2_INT | H264_INT | VP9_INT;
  assert(invoke(&fake) == 0);
  assert(session.dispatches == 1 && session.active1_dispatches == 1 &&
         session.active2_dispatches == 1 && session.other_dispatches == 1 &&
         session.observed_mask == OWNED_INT &&
         (fake.ictrl & OWNED_INT) == 0 &&
         (fake.ictrl & PRESERVED_CONFIG) == PRESERVED_CONFIG);

  assert(invoke(&fake) == -ENOENT && session.fault && !fake.enabled &&
         session.errors == 1);
  assert(bcm2711_rpivid_irq_close(&session) == -EUCLEAN);
  assert(bcm2711_rpivid_irq_recover_close(&session) == 0 &&
         session.identity == NULL && !fake.attached && !fake.enabled);

  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_rpivid_irq_start(&session) == 0);
  fake.ictrl |= ACTIVE1_INT | ACTIVE2_INT;
  fake.events_count = 0;
  assert(bcm2711_rpivid_irq_restore(&session) == 0);
  assert(fake.events[0] == EVENT_DISABLE &&
         fake.events[fake.events_count - 1] == EVENT_DETACH &&
         (fake.ictrl & OWNED_INT) == 0 &&
         (fake.ictrl & ACTIVE_EN) == 0 &&
         (fake.ictrl & PRESERVED_CONFIG) == PRESERVED_CONFIG);
  assert(bcm2711_rpivid_irq_close(&session) == 0 &&
         session.identity == NULL);

  assert(init_irq(&session, &fake) == 0);
  fake.attach_error = -EBUSY;
  assert(bcm2711_rpivid_irq_start(&session) == -EBUSY && !session.fault &&
         fake.write_calls == 0);
  fake.attach_error = 0;
  assert(bcm2711_rpivid_irq_start(&session) == 0);
  assert(bcm2711_rpivid_irq_close(&session) == 0);

  assert(init_irq(&session, &fake) == 0);
  fake.enable_error = -EIO;
  assert(bcm2711_rpivid_irq_start(&session) == -EIO && session.fault &&
         fake.attached && !fake.enabled);
  fake.enable_error = 0;
  assert(bcm2711_rpivid_irq_recover_close(&session) == 0);

  for (unsigned int index = 0; index < 2; index++)
    {
      assert(init_irq(&session, &fake) == 0);
      fake.fail_write_index = (int)index;
      assert(bcm2711_rpivid_irq_start(&session) == -EIO && session.fault);
      fake.fail_write_index = -1;
      assert(bcm2711_rpivid_irq_recover_close(&session) == 0);
    }

  for (unsigned int index = 1; index < 5; index++)
    {
      assert(init_irq(&session, &fake) == 0);
      fake.fail_read_index = (int)index;
      assert(bcm2711_rpivid_irq_start(&session) == -EIO && session.fault);
      fake.fail_read_index = -1;
      assert(bcm2711_rpivid_irq_recover_close(&session) == 0);
    }

  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_rpivid_irq_start(&session) == 0);
  fake.ictrl |= ACTIVE1_INT;
  fake.fail_read_index = (int)fake.read_calls;
  assert(invoke(&fake) == -EIO && session.fault && !fake.enabled);
  fake.fail_read_index = -1;
  assert(bcm2711_rpivid_irq_recover_close(&session) == 0);

  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_rpivid_irq_start(&session) == 0);
  fake.ictrl |= ACTIVE1_INT;
  fake.fail_write_index = (int)fake.write_calls;
  assert(invoke(&fake) == -EIO && session.fault && !fake.enabled);
  fake.fail_write_index = -1;
  assert(bcm2711_rpivid_irq_recover_close(&session) == 0);

  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_rpivid_irq_start(&session) == 0);
  fake.ictrl |= ACTIVE2_INT;
  fake.fail_read_index = (int)fake.read_calls + 1;
  assert(invoke(&fake) == -EIO && session.fault);
  fake.fail_read_index = -1;
  assert(bcm2711_rpivid_irq_recover_close(&session) == 0);

  assert(init_irq(&session, &fake) == 0);
  assert(bcm2711_rpivid_irq_start(&session) == 0);
  fake.disable_error = -EIO;
  assert(bcm2711_rpivid_irq_close(&session) == -EIO && session.fault);
  fake.disable_error = 0;
  assert(bcm2711_rpivid_irq_recover_close(&session) == 0);
  return 0;
}
