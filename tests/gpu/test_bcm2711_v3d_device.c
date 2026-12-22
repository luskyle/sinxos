/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/gpu/bcm2711_v3d_device.h"

#define MAX_EVENTS 32u

enum event_e
{
  EVENT_POWER_SET,
  EVENT_CLOCK_SET,
  EVENT_RESET_OPEN,
  EVENT_RESET_EXECUTE,
  EVENT_RESET_CLOSE,
  EVENT_RESET_RECOVER,
  EVENT_READ_IDENTITY
};

struct event_s
{
  enum event_e type;
  bool value;
};

struct fake_device_s
{
  bool power_on;
  bool power_exists;
  bool clock_enabled;
  bool in_irq;
  bool reset_active;
  bool ignore_power_set;
  bool ignore_clock_set;
  bool drop_power_after_reset;
  bool drop_clock_after_reset;
  bool drop_power_after_read;
  bool drop_clock_after_read;
  int power_state_ret;
  int power_set_ret;
  int clock_set_ret;
  int clock_ret;
  int reset_open_ret;
  int reset_execute_ret;
  int reset_close_ret;
  int reset_recover_ret;
  int read_ret;
  unsigned int events_count;
  struct event_s events[MAX_EVENTS];
};

static struct fake_device_s *g_fake;

bool up_interrupt_context(void)
{
  return g_fake->in_irq;
}

static void add_event(enum event_e type, bool value)
{
  assert(g_fake->events_count < MAX_EVENTS);
  g_fake->events[g_fake->events_count++] =
    (struct event_s){ .type = type, .value = value };
}

static int fake_power_state(void *context, bool *on, bool *exists)
{
  struct fake_device_s *fake = context;

  assert(context == g_fake);
  if (fake->power_state_ret != 0)
    {
      return fake->power_state_ret;
    }
  *on = fake->power_on;
  *exists = fake->power_exists;
  return 0;
}

static int fake_power_set(void *context, bool on)
{
  struct fake_device_s *fake = context;

  assert(context == g_fake);
  add_event(EVENT_POWER_SET, on);
  if (fake->power_set_ret != 0)
    {
      return fake->power_set_ret;
    }
  if (!fake->ignore_power_set)
    {
      fake->power_on = on;
    }
  return 0;
}

static int fake_clock_state(void *context, bool *enabled)
{
  struct fake_device_s *fake = context;

  assert(context == g_fake);
  if (fake->clock_ret != 0)
    {
      return fake->clock_ret;
    }
  *enabled = fake->clock_enabled;
  return 0;
}

static int fake_clock_set(void *context, bool enabled)
{
  struct fake_device_s *fake = context;

  assert(context == g_fake);
  add_event(EVENT_CLOCK_SET, enabled);
  if (fake->clock_set_ret != 0)
    {
      return fake->clock_set_ret;
    }
  if (!fake->ignore_clock_set)
    {
      fake->clock_enabled = enabled;
    }
  return 0;
}

static int fake_reset_open(void *context)
{
  struct fake_device_s *fake = context;

  assert(context == g_fake);
  add_event(EVENT_RESET_OPEN, true);
  if (fake->reset_open_ret != 0)
    {
      return fake->reset_open_ret;
    }
  assert(!fake->reset_active);
  fake->reset_active = true;
  return 0;
}

static int fake_reset_execute(void *context)
{
  struct fake_device_s *fake = context;

  assert(context == g_fake && fake->reset_active);
  add_event(EVENT_RESET_EXECUTE, true);
  if (fake->reset_execute_ret != 0)
    {
      return fake->reset_execute_ret;
    }
  if (fake->drop_power_after_reset)
    {
      fake->power_on = false;
    }
  if (fake->drop_clock_after_reset)
    {
      fake->clock_enabled = false;
    }
  return 0;
}

static int fake_reset_close(void *context)
{
  struct fake_device_s *fake = context;

  assert(context == g_fake && fake->reset_active);
  add_event(EVENT_RESET_CLOSE, true);
  if (fake->reset_close_ret != 0)
    {
      return fake->reset_close_ret;
    }
  fake->reset_active = false;
  return 0;
}

static int fake_reset_recover(void *context)
{
  struct fake_device_s *fake = context;

  assert(context == g_fake && fake->reset_active);
  add_event(EVENT_RESET_RECOVER, true);
  if (fake->reset_recover_ret != 0)
    {
      return fake->reset_recover_ret;
    }
  fake->reset_active = false;
  return 0;
}

static int fake_read_identity(void *context,
                              struct bcm2711_v3d_identity_s *identity)
{
  struct fake_device_s *fake = context;

  assert(context == g_fake && fake->reset_active);
  add_event(EVENT_READ_IDENTITY, true);
  if (fake->read_ret != 0)
    {
      return fake->read_ret;
    }

  *identity = (struct bcm2711_v3d_identity_s)
    {
      .hub_base = 0xfec00000u,
      .core_base = 0xfec04000u,
      .hub_ident0 = 0x11223344u,
      .hub_ident1 = 0x00012234u,
      .hub_ident2 = 0x00000100u,
      .hub_ident3 = 0x42000000u,
      .core_ident0 = 0x45000000u,
      .core_ident1 = 0x18100107u,
      .core_ident2 = 1u,
      .technology_version = 42u,
      .revision = 2u,
      .cores = 1u,
      .hosts = 2u,
      .has_mmu = true
    };
  if (fake->drop_power_after_read)
    {
      fake->power_on = false;
    }
  if (fake->drop_clock_after_read)
    {
      fake->clock_enabled = false;
    }
  return 0;
}

static const struct bcm2711_v3d_device_ops_s g_ops =
{
  .power_state = fake_power_state,
  .power_set = fake_power_set,
  .clock_state = fake_clock_state,
  .clock_set = fake_clock_set,
  .reset_open = fake_reset_open,
  .reset_execute = fake_reset_execute,
  .reset_close = fake_reset_close,
  .reset_recover_close = fake_reset_recover,
  .read_identity = fake_read_identity
};

static void reset_fake(struct fake_device_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->power_exists = true;
  fake->clock_enabled = true;
  fake->power_state_ret = 0;
  fake->power_set_ret = 0;
  fake->clock_set_ret = 0;
  fake->clock_ret = 0;
  fake->reset_open_ret = 0;
  fake->reset_execute_ret = 0;
  fake->reset_close_ret = 0;
  fake->reset_recover_ret = 0;
  fake->read_ret = 0;
  g_fake = fake;
}

static int init_device(struct bcm2711_v3d_device_s *session,
                       struct fake_device_s *fake)
{
  reset_fake(fake);
  memset(session, 0, sizeof(*session));
  return bcm2711_v3d_device_initialize(session, &g_ops, fake);
}

static void expect_event(const struct fake_device_s *fake, unsigned int index,
                         enum event_e type, bool value)
{
  assert(index < fake->events_count);
  assert(fake->events[index].type == type);
  assert(fake->events[index].value == value);
}

static void test_missing_callbacks(void)
{
  struct bcm2711_v3d_device_ops_s ops;
  struct bcm2711_v3d_device_s session;
  struct fake_device_s fake;

  reset_fake(&fake);
  memset(&session, 0, sizeof(session));
  assert(bcm2711_v3d_device_initialize(NULL, &g_ops, &fake) == -EINVAL);
  assert(bcm2711_v3d_device_initialize(&session, NULL, &fake) == -EINVAL);
  for (unsigned int index = 0; index < 9; index++)
    {
      ops = g_ops;
      switch (index)
        {
          case 0: ops.power_state = NULL; break;
          case 1: ops.power_set = NULL; break;
          case 2: ops.clock_state = NULL; break;
          case 3: ops.clock_set = NULL; break;
          case 4: ops.reset_open = NULL; break;
          case 5: ops.reset_execute = NULL; break;
          case 6: ops.reset_close = NULL; break;
          case 7: ops.reset_recover_close = NULL; break;
          default: ops.read_identity = NULL; break;
        }
      assert(bcm2711_v3d_device_initialize(&session, &ops, &fake) ==
             -EINVAL);
    }
  assert(fake.events_count == 0);
}

int main(void)
{
  struct bcm2711_v3d_device_s session;
  struct bcm2711_v3d_device_s copy;
  struct fake_device_s fake;

  test_missing_callbacks();

  reset_fake(&fake);
  fake.power_exists = false;
  memset(&session, 0, sizeof(session));
  assert(bcm2711_v3d_device_initialize(&session, &g_ops, &fake) == -ENODEV);
  assert(session.identity == NULL && fake.events_count == 0);
  reset_fake(&fake);
  fake.power_state_ret = 7;
  assert(bcm2711_v3d_device_initialize(&session, &g_ops, &fake) == -EIO);
  reset_fake(&fake);
  fake.clock_enabled = false;
  assert(bcm2711_v3d_device_initialize(&session, &g_ops, &fake) == 0);
  assert(!session.clock_original_enabled &&
         !session.clock_current_enabled &&
         bcm2711_v3d_device_close(&session) == 0);
  reset_fake(&fake);
  fake.clock_ret = -ETIMEDOUT;
  assert(bcm2711_v3d_device_initialize(&session, &g_ops, &fake) ==
         -ETIMEDOUT);

  assert(init_device(&session, &fake) == 0);
  assert(session.ready && !session.started && !session.fault &&
         !session.power_original_on && !session.power_current_on &&
         fake.events_count == 0);
  assert(bcm2711_v3d_device_initialize(&session, &g_ops, &fake) == -EBUSY);

  assert(bcm2711_v3d_device_start(&session) == 0);
  assert(session.started && session.identity == &session &&
         session.reset_owned && session.power_owned &&
         session.power_current_on && session.hardware.technology_version == 42 &&
         session.hardware.cores == 1 && session.hardware.has_mmu);
  assert(fake.events_count == 4);
  expect_event(&fake, 0, EVENT_POWER_SET, true);
  expect_event(&fake, 1, EVENT_RESET_OPEN, true);
  expect_event(&fake, 2, EVENT_RESET_EXECUTE, true);
  expect_event(&fake, 3, EVENT_READ_IDENTITY, true);
  assert(fake.power_on && fake.reset_active);
  assert(bcm2711_v3d_device_start(&session) == -EBUSY);

  assert(bcm2711_v3d_device_restore(&session) == 0);
  assert(!session.started && !session.reset_owned && !session.fault &&
         session.ready && !session.power_current_on);
  assert(fake.events_count == 6);
  expect_event(&fake, 4, EVENT_RESET_CLOSE, true);
  expect_event(&fake, 5, EVENT_POWER_SET, false);
  assert(!fake.power_on && !fake.reset_active);

  assert(bcm2711_v3d_device_start(&session) == 0);
  assert(bcm2711_v3d_device_close(&session) == 0 &&
         session.identity == NULL && !fake.power_on && !fake.reset_active);
  assert(fake.events_count == 12);
  expect_event(&fake, 10, EVENT_RESET_CLOSE, true);
  expect_event(&fake, 11, EVENT_POWER_SET, false);

  reset_fake(&fake);
  fake.power_on = true;
  memset(&session, 0, sizeof(session));
  assert(bcm2711_v3d_device_initialize(&session, &g_ops, &fake) == 0);
  assert(session.power_original_on && session.power_current_on &&
         fake.events_count == 0);
  assert(bcm2711_v3d_device_start(&session) == 0);
  assert(fake.events_count == 3);
  expect_event(&fake, 0, EVENT_RESET_OPEN, true);
  expect_event(&fake, 1, EVENT_RESET_EXECUTE, true);
  expect_event(&fake, 2, EVENT_READ_IDENTITY, true);
  assert(bcm2711_v3d_device_close(&session) == 0);
  assert(fake.events_count == 4);
  expect_event(&fake, 3, EVENT_RESET_CLOSE, true);
  assert(fake.power_on && !fake.reset_active);

  /* Both original domain and clock are off: power before clock on start,
   * and clock before power off on close. */
  reset_fake(&fake);
  fake.clock_enabled = false;
  memset(&session, 0, sizeof(session));
  assert(bcm2711_v3d_device_initialize(&session, &g_ops, &fake) == 0);
  assert(!session.power_original_on && !session.clock_original_enabled);
  assert(bcm2711_v3d_device_start(&session) == 0);
  assert(fake.events_count == 5);
  expect_event(&fake, 0, EVENT_POWER_SET, true);
  expect_event(&fake, 1, EVENT_CLOCK_SET, true);
  expect_event(&fake, 2, EVENT_RESET_OPEN, true);
  expect_event(&fake, 3, EVENT_RESET_EXECUTE, true);
  expect_event(&fake, 4, EVENT_READ_IDENTITY, true);
  assert(bcm2711_v3d_device_close(&session) == 0);
  assert(fake.events_count == 8);
  expect_event(&fake, 5, EVENT_RESET_CLOSE, true);
  expect_event(&fake, 6, EVENT_CLOCK_SET, false);
  expect_event(&fake, 7, EVENT_POWER_SET, false);
  assert(!fake.power_on && !fake.clock_enabled && !fake.reset_active);

  /* Domain already on but clock originally off: only clock is toggled. */
  reset_fake(&fake);
  fake.power_on = true;
  fake.clock_enabled = false;
  memset(&session, 0, sizeof(session));
  assert(bcm2711_v3d_device_initialize(&session, &g_ops, &fake) == 0);
  assert(session.power_original_on && !session.clock_original_enabled);
  assert(bcm2711_v3d_device_start(&session) == 0);
  assert(fake.events_count == 4);
  expect_event(&fake, 0, EVENT_CLOCK_SET, true);
  expect_event(&fake, 1, EVENT_RESET_OPEN, true);
  expect_event(&fake, 2, EVENT_RESET_EXECUTE, true);
  expect_event(&fake, 3, EVENT_READ_IDENTITY, true);
  assert(bcm2711_v3d_device_close(&session) == 0);
  assert(fake.events_count == 6);
  expect_event(&fake, 4, EVENT_RESET_CLOSE, true);
  expect_event(&fake, 5, EVENT_CLOCK_SET, false);
  assert(fake.power_on && !fake.clock_enabled && !fake.reset_active);

  assert(init_device(&session, &fake) == 0);
  assert(bcm2711_v3d_device_restore(&session) == 0 &&
         fake.events_count == 0);

  assert(init_device(&session, &fake) == 0);
  fake.power_set_ret = -EIO;
  assert(bcm2711_v3d_device_start(&session) == -EIO && session.fault &&
         !session.reset_owned && session.power_owned);
  assert(bcm2711_v3d_device_start(&session) == -EUCLEAN);
  assert(bcm2711_v3d_device_restore(&session) == -EUCLEAN);
  assert(bcm2711_v3d_device_close(&session) == -EUCLEAN);
  fake.power_set_ret = 0;
  assert(bcm2711_v3d_device_recover_close(&session) == 0 &&
         session.identity == NULL && !fake.power_on);

  assert(init_device(&session, &fake) == 0);
  fake.ignore_power_set = true;
  assert(bcm2711_v3d_device_start(&session) == -EUCLEAN && session.fault);
  fake.ignore_power_set = false;
  assert(bcm2711_v3d_device_recover_close(&session) == 0 && !fake.power_on);

  assert(init_device(&session, &fake) == 0);
  fake.reset_open_ret = -EIO;
  assert(bcm2711_v3d_device_start(&session) == -EIO && session.fault &&
         fake.power_on && !session.reset_owned);
  fake.reset_open_ret = 0;
  assert(bcm2711_v3d_device_recover_close(&session) == 0 && !fake.power_on);
  assert(fake.events_count == 3);
  expect_event(&fake, 0, EVENT_POWER_SET, true);
  expect_event(&fake, 1, EVENT_RESET_OPEN, true);
  expect_event(&fake, 2, EVENT_POWER_SET, false);

  assert(init_device(&session, &fake) == 0);
  fake.reset_execute_ret = -ETIMEDOUT;
  assert(bcm2711_v3d_device_start(&session) == -ETIMEDOUT &&
         session.fault && session.reset_owned);
  fake.reset_execute_ret = 0;
  assert(bcm2711_v3d_device_recover_close(&session) == 0 && !fake.power_on);
  assert(fake.events_count == 5);
  expect_event(&fake, 2, EVENT_RESET_EXECUTE, true);
  expect_event(&fake, 3, EVENT_RESET_RECOVER, true);
  expect_event(&fake, 4, EVENT_POWER_SET, false);

  assert(init_device(&session, &fake) == 0);
  fake.read_ret = -EIO;
  assert(bcm2711_v3d_device_start(&session) == -EIO && session.fault &&
         session.reset_owned);
  fake.read_ret = 0;
  assert(bcm2711_v3d_device_recover_close(&session) == 0 && !fake.power_on);
  assert(fake.events_count == 6);
  expect_event(&fake, 3, EVENT_READ_IDENTITY, true);
  expect_event(&fake, 4, EVENT_RESET_RECOVER, true);
  expect_event(&fake, 5, EVENT_POWER_SET, false);

  assert(init_device(&session, &fake) == 0);
  fake.drop_clock_after_reset = true;
  assert(bcm2711_v3d_device_start(&session) == -EAGAIN && session.fault);
  fake.drop_clock_after_reset = false;
  assert(bcm2711_v3d_device_recover_close(&session) == 0 && !fake.power_on);
  assert(fake.events_count == 6);
  expect_event(&fake, 3, EVENT_CLOCK_SET, true);
  expect_event(&fake, 4, EVENT_RESET_RECOVER, true);
  expect_event(&fake, 5, EVENT_POWER_SET, false);

  assert(init_device(&session, &fake) == 0);
  fake.drop_power_after_read = true;
  assert(bcm2711_v3d_device_start(&session) == -EAGAIN && session.fault);
  fake.drop_power_after_read = false;
  assert(bcm2711_v3d_device_recover_close(&session) == 0 && !fake.power_on);
  assert(fake.events_count == 7);
  expect_event(&fake, 4, EVENT_POWER_SET, true);
  expect_event(&fake, 5, EVENT_RESET_RECOVER, true);
  expect_event(&fake, 6, EVENT_POWER_SET, false);

  assert(init_device(&session, &fake) == 0);
  fake.drop_clock_after_read = true;
  assert(bcm2711_v3d_device_start(&session) == -EAGAIN && session.fault);
  fake.drop_clock_after_read = false;
  assert(bcm2711_v3d_device_recover_close(&session) == 0 && !fake.power_on);
  assert(fake.events_count == 7);
  expect_event(&fake, 4, EVENT_CLOCK_SET, true);
  expect_event(&fake, 5, EVENT_RESET_RECOVER, true);
  expect_event(&fake, 6, EVENT_POWER_SET, false);

  assert(init_device(&session, &fake) == 0);
  assert(bcm2711_v3d_device_start(&session) == 0);
  fake.power_on = false;
  assert(bcm2711_v3d_device_close(&session) == -EAGAIN && session.fault &&
         session.identity == &session);
  fake.power_on = true;
  assert(bcm2711_v3d_device_recover_close(&session) == 0 && !fake.power_on);

  assert(init_device(&session, &fake) == 0);
  assert(bcm2711_v3d_device_start(&session) == 0);
  fake.clock_enabled = false;
  assert(bcm2711_v3d_device_close(&session) == -EAGAIN && session.fault);
  assert(bcm2711_v3d_device_recover_close(&session) == 0 && !fake.power_on);
  assert(fake.events_count == 7);
  expect_event(&fake, 4, EVENT_CLOCK_SET, true);
  expect_event(&fake, 5, EVENT_RESET_RECOVER, true);
  expect_event(&fake, 6, EVENT_POWER_SET, false);

  assert(init_device(&session, &fake) == 0);
  fake.in_irq = true;
  assert(bcm2711_v3d_device_start(&session) == -EPERM);
  assert(bcm2711_v3d_device_restore(&session) == -EPERM);
  assert(bcm2711_v3d_device_close(&session) == -EPERM);
  assert(bcm2711_v3d_device_recover_close(&session) == -EPERM);
  fake.in_irq = false;
  assert(bcm2711_v3d_device_close(&session) == 0);

  assert(init_device(&session, &fake) == 0);
  assert(bcm2711_v3d_device_start(&session) == 0);
  copy = session;
  assert(bcm2711_v3d_device_start(&copy) == -ENODEV);
  assert(bcm2711_v3d_device_close(&session) == 0);
  assert(bcm2711_v3d_device_close(&session) == -ENODEV);

  return 0;
}
