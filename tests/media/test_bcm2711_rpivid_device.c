/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_device.h"

struct fake_device_s
{
  bool enabled;
  bool original_enabled;
  bool acquired;
  bool restore_called;
  bool recover_called;
  bool change_after_identity;
  bool disable_after_cycle_identity;
  bool wrong_clock_read;
  bool in_irq;
  int acquire_error;
  int set_error;
  int restore_error;
  int recover_error;
  int identity_error;
  unsigned int state_calls;
  unsigned int set_calls;
  unsigned int identity_calls;
};

static struct fake_device_s *g_fake;

bool up_interrupt_context(void)
{
  return g_fake != NULL && g_fake->in_irq;
}

static int fake_clock_state(void *context, bool *enabled)
{
  struct fake_device_s *fake = context;

  assert(fake == g_fake && enabled != NULL);
  fake->state_calls++;
  *enabled = fake->wrong_clock_read ? !fake->enabled : fake->enabled;
  fake->wrong_clock_read = false;
  return 0;
}

static int fake_clock_acquire(void *context)
{
  struct fake_device_s *fake = context;

  assert(fake == g_fake && !fake->acquired);
  if (fake->acquire_error != 0)
    {
      return fake->acquire_error;
    }
  fake->acquired = true;
  return 0;
}

static int fake_clock_set(void *context, bool enabled)
{
  struct fake_device_s *fake = context;

  assert(fake == g_fake && fake->acquired);
  fake->set_calls++;
  if (fake->set_error != 0)
    {
      return fake->set_error;
    }
  fake->enabled = enabled;
  return 0;
}

static int fake_clock_restore(void *context)
{
  struct fake_device_s *fake = context;

  assert(fake == g_fake && fake->acquired);
  fake->restore_called = true;
  if (fake->restore_error != 0)
    {
      return fake->restore_error;
    }
  fake->enabled = fake->original_enabled;
  fake->acquired = false;
  return 0;
}

static int fake_clock_recover(void *context)
{
  struct fake_device_s *fake = context;

  assert(fake == g_fake);
  fake->recover_called = true;
  if (fake->recover_error != 0)
    {
      return fake->recover_error;
    }
  fake->enabled = fake->original_enabled;
  fake->acquired = false;
  return 0;
}

static int fake_identity(void *context,
                         struct bcm2711_rpivid_identity_s *identity)
{
  struct fake_device_s *fake = context;

  assert(fake == g_fake && identity != NULL);
  fake->identity_calls++;
  if (fake->identity_error != 0)
    {
      return fake->identity_error;
    }
  if (fake->change_after_identity)
    {
      fake->enabled = false;
    }
  if (fake->disable_after_cycle_identity && fake->identity_calls == 2u)
    {
      fake->enabled = false;
    }
  memset(identity, 0, sizeof(*identity));
  identity->version = 0x10000u;
  identity->ictrl = 8u;
  return 0;
}

static const struct bcm2711_rpivid_device_ops_s g_ops =
{
  .clock_state = fake_clock_state,
  .clock_acquire = fake_clock_acquire,
  .clock_set = fake_clock_set,
  .clock_restore = fake_clock_restore,
  .clock_recover_close = fake_clock_recover,
  .read_identity = fake_identity
};

static void reset_fake(struct fake_device_s *fake, bool enabled)
{
  memset(fake, 0, sizeof(*fake));
  fake->enabled = enabled;
  fake->original_enabled = enabled;
  g_fake = fake;
}

static int init_device(struct bcm2711_rpivid_device_s *session,
                       struct fake_device_s *fake, bool enabled)
{
  reset_fake(fake, enabled);
  memset(session, 0, sizeof(*session));
  return bcm2711_rpivid_device_initialize(session, &g_ops, fake);
}

int main(void)
{
  struct bcm2711_rpivid_device_s session;
  struct fake_device_s fake;

  reset_fake(&fake, true);
  memset(&session, 0, sizeof(session));
  assert(bcm2711_rpivid_device_initialize(NULL, &g_ops, &fake) == -EINVAL);
  assert(bcm2711_rpivid_device_initialize(&session, NULL, &fake) == -EINVAL);
  assert(init_device(&session, &fake, true) == 0);
  assert(session.ready && !session.started && !session.fault &&
         session.clock_original_enabled && session.clock_current_enabled &&
         !session.clock_owned && fake.state_calls == 1 &&
         fake.set_calls == 0 && fake.identity_calls == 0 && !fake.acquired);
  assert(bcm2711_rpivid_device_initialize(&session, &g_ops, &fake) ==
         -EBUSY);

  assert(bcm2711_rpivid_device_start(&session) == 0);
  assert(session.started && session.clock_owned && session.hardware.version &&
         fake.acquired && fake.set_calls == 0 && fake.identity_calls == 1 &&
         fake.state_calls == 3);
  assert(bcm2711_rpivid_device_start(&session) == -EBUSY);
  fake.enabled = false;
  assert(bcm2711_rpivid_device_restore(&session) == -EUCLEAN && session.fault &&
         session.clock_owned && !fake.restore_called);
  fake.recover_error = -EIO;
  assert(bcm2711_rpivid_device_recover_close(&session) == -EIO &&
         session.fault && fake.recover_called);
  fake.recover_error = 0;
  assert(bcm2711_rpivid_device_recover_close(&session) == 0 &&
         session.identity == NULL && !fake.acquired);

  assert(init_device(&session, &fake, true) == 0);
  assert(bcm2711_rpivid_device_start(&session) == 0);
  assert(bcm2711_rpivid_device_close(&session) == 0 &&
         session.identity == NULL && fake.restore_called &&
         !fake.acquired);

  assert(init_device(&session, &fake, false) == 0);
  assert(bcm2711_rpivid_device_start(&session) == 0);
  assert(fake.set_calls == 1 && fake.enabled && session.hardware.version &&
         fake.state_calls == 4);
  assert(bcm2711_rpivid_device_close(&session) == 0 &&
         session.identity == NULL && !fake.enabled && !fake.acquired);

  assert(init_device(&session, &fake, false) == 0);
  fake.acquire_error = -EBUSY;
  assert(bcm2711_rpivid_device_start(&session) == -EBUSY && session.fault &&
         !session.clock_owned);
  assert(bcm2711_rpivid_device_close(&session) == -EUCLEAN);
  assert(bcm2711_rpivid_device_recover_close(&session) == 0 &&
         session.identity == NULL);

  assert(init_device(&session, &fake, false) == 0);
  fake.set_error = -EIO;
  assert(bcm2711_rpivid_device_start(&session) == -EIO && session.fault &&
         session.clock_owned);
  fake.set_error = 0;
  assert(bcm2711_rpivid_device_recover_close(&session) == 0 &&
         fake.recover_called && !fake.acquired);

  assert(init_device(&session, &fake, true) == 0);
  fake.identity_error = -EIO;
  assert(bcm2711_rpivid_device_start(&session) == -EIO && session.fault &&
         session.clock_owned);
  assert(bcm2711_rpivid_device_recover_close(&session) == 0);

  assert(init_device(&session, &fake, true) == 0);
  fake.change_after_identity = true;
  assert(bcm2711_rpivid_device_start(&session) == -EUCLEAN &&
         session.fault && session.clock_owned);
  assert(bcm2711_rpivid_device_recover_close(&session) == 0);

  assert(init_device(&session, &fake, false) == 0);
  fake.enabled = true;
  assert(bcm2711_rpivid_device_start(&session) == -EUCLEAN && session.fault &&
         session.clock_owned);
  assert(bcm2711_rpivid_device_recover_close(&session) == 0);

  assert(init_device(&session, &fake, true) == 0);
  assert(bcm2711_rpivid_device_cycle_clock(&session) == -EINVAL &&
         fake.set_calls == 0 && !session.fault);
  assert(bcm2711_rpivid_device_start(&session) == 0);
  assert(bcm2711_rpivid_device_cycle_clock(&session) == 0 &&
         fake.enabled && fake.set_calls == 2 && fake.identity_calls == 2 &&
         session.clock_current_enabled && !session.fault);
  assert(bcm2711_rpivid_device_close(&session) == 0 &&
         session.identity == NULL && !fake.acquired);

  assert(init_device(&session, &fake, false) == 0);
  assert(bcm2711_rpivid_device_start(&session) == 0);
  assert(bcm2711_rpivid_device_cycle_clock(&session) == 0 &&
         fake.enabled && fake.set_calls == 3 && fake.identity_calls == 2);
  assert(bcm2711_rpivid_device_close(&session) == 0 &&
         session.identity == NULL && !fake.enabled && !fake.acquired);

  assert(init_device(&session, &fake, true) == 0);
  assert(bcm2711_rpivid_device_start(&session) == 0);
  fake.wrong_clock_read = true;
  assert(bcm2711_rpivid_device_cycle_clock(&session) == -EUCLEAN &&
         session.fault && fake.set_calls == 0 && session.clock_owned);
  assert(bcm2711_rpivid_device_recover_close(&session) == 0 &&
         fake.recover_called && fake.enabled && !fake.acquired);

  assert(init_device(&session, &fake, true) == 0);
  assert(bcm2711_rpivid_device_start(&session) == 0);
  fake.set_error = -EIO;
  assert(bcm2711_rpivid_device_cycle_clock(&session) == -EIO &&
         session.fault && session.clock_owned);
  fake.set_error = 0;
  assert(bcm2711_rpivid_device_recover_close(&session) == 0 &&
         fake.enabled && !fake.acquired);

  assert(init_device(&session, &fake, true) == 0);
  assert(bcm2711_rpivid_device_start(&session) == 0);
  fake.identity_error = -EIO;
  assert(bcm2711_rpivid_device_cycle_clock(&session) == -EIO &&
         session.fault && fake.enabled);
  fake.identity_error = 0;
  assert(bcm2711_rpivid_device_recover_close(&session) == 0 &&
         fake.enabled && !fake.acquired);

  assert(init_device(&session, &fake, true) == 0);
  assert(bcm2711_rpivid_device_start(&session) == 0);
  fake.disable_after_cycle_identity = true;
  assert(bcm2711_rpivid_device_cycle_clock(&session) == -EUCLEAN &&
         session.fault && !fake.enabled);
  assert(bcm2711_rpivid_device_recover_close(&session) == 0 &&
         fake.enabled && !fake.acquired);

  assert(init_device(&session, &fake, true) == 0);
  assert(bcm2711_rpivid_device_start(&session) == 0);
  assert(bcm2711_rpivid_device_restore(&session) == 0 &&
         !session.clock_owned && !session.started && fake.restore_called);
  assert(init_device(&session, &fake, true) == 0);
  assert(bcm2711_rpivid_device_start(&session) == 0);
  fake.in_irq = true;
  assert(bcm2711_rpivid_device_cycle_clock(&session) == -EPERM);
  assert(bcm2711_rpivid_device_restore(&session) == -EPERM);
  assert(bcm2711_rpivid_device_close(&session) == -EPERM);
  assert(bcm2711_rpivid_device_recover_close(&session) == -EPERM);
  fake.in_irq = false;
  assert(bcm2711_rpivid_device_recover_close(&session) == 0);
  return 0;
}
