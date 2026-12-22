// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/media/bcm2835_unicam_irq.h"
#include "drivers/media/bcm2835_unicam_irq_capture.h"

#define TEST_BASE ((uintptr_t)0x1000u)
#define ICTL_OFFSET 0x100u
#define ISTA_OFFSET 0x104u
#define LC_VALUE UINT32_C(0x12340000)
#define ALL_EVENTS BCM2835_UNICAM_IRQ_EVENTS
#define FE BCM2835_UNICAM_IRQ_FE
#define FS BCM2835_UNICAM_IRQ_FS
#define IBOB BCM2835_UNICAM_IRQ_IBOB
#define LIP BCM2835_UNICAM_IRQ_LIP

enum event_e
{
  EVENT_ATTACH,
  EVENT_DETACH,
  EVENT_ENABLE,
  EVENT_DISABLE
};

struct fake_s
{
  uint32_t ictl;
  uint32_t ista;
  unsigned int reads;
  unsigned int writes;
  unsigned int barriers;
  unsigned int relax_calls;
  int fail_read_index;
  int fail_write_index;
  bool ignore_w1c;
  bool attached;
  bool enabled;
  unsigned int irq;
  bcm2835_unicam_irq_handler_t handler;
  void *argument;
  bool fail_attach;
  bool fail_detach;
  bool fail_enable;
  bool fail_disable;
  unsigned int event_count;
  enum event_e events[32];
};

static struct fake_s g_fake;
static bool g_interrupt;
static unsigned int g_scenarios;
static unsigned int g_complete_calls;
static int g_complete_ret;
static unsigned int g_notify_calls;
static uint32_t g_notify_events;
static void *g_notify_context;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static void event(enum event_e value)
{
  assert(g_fake.event_count < sizeof(g_fake.events) / sizeof(g_fake.events[0]));
  g_fake.events[g_fake.event_count++] = value;
}

static void notified(void *context, uint32_t events)
{
  g_notify_context = context;
  g_notify_events = events;
  g_notify_calls++;
}

static int mmio_read(void *context, uintptr_t base, uint32_t offset,
                     uint32_t *value)
{
  unsigned int index = g_fake.reads++;

  assert(context == &g_fake && base == TEST_BASE && value != NULL);
  if (g_fake.fail_read_index >= 0 && index == (unsigned int)g_fake.fail_read_index)
    {
      return -EIO;
    }
  if (offset == ICTL_OFFSET)
    {
      *value = g_fake.ictl;
    }
  else if (offset == ISTA_OFFSET)
    {
      *value = g_fake.ista;
    }
  else
    {
      assert(false);
    }
  return 0;
}

static int mmio_write(void *context, uintptr_t base, uint32_t offset,
                      uint32_t value)
{
  unsigned int index = g_fake.writes++;

  assert(context == &g_fake && base == TEST_BASE);
  if (g_fake.fail_write_index >= 0 && index == (unsigned int)g_fake.fail_write_index)
    {
      return -EIO;
    }
  if (offset == ICTL_OFFSET)
    {
      assert((value & LC_VALUE) == LC_VALUE);
      g_fake.ictl = value;
    }
  else if (offset == ISTA_OFFSET)
    {
      assert((value & ~ALL_EVENTS) == 0);
      if (!g_fake.ignore_w1c)
        {
          g_fake.ista &= ~value;
        }
    }
  else
    {
      assert(false);
    }
  return 0;
}

static void mmio_barrier(void *context)
{
  assert(context == &g_fake);
  g_fake.barriers++;
}

static void mmio_relax(void *context)
{
  assert(context == &g_fake);
  g_fake.relax_calls++;
}

static const struct bcm2835_unicam_ops_s g_mmio_ops =
{
  .read32 = mmio_read,
  .write32 = mmio_write,
  .barrier = mmio_barrier,
  .relax = mmio_relax
};

static int gic_attach(void *context, unsigned int irq,
                      bcm2835_unicam_irq_handler_t handler, void *argument)
{
  (void)context;
  event(EVENT_ATTACH);
  if (g_fake.fail_attach)
    {
      return -EIO;
    }
  if (g_fake.attached)
    {
      return -EBUSY;
    }
  g_fake.attached = true;
  g_fake.enabled = false;
  g_fake.irq = irq;
  g_fake.handler = handler;
  g_fake.argument = argument;
  return 0;
}

static int gic_detach(void *context, unsigned int irq,
                      bcm2835_unicam_irq_handler_t handler, void *argument)
{
  (void)context;
  event(EVENT_DETACH);
  if (g_fake.fail_detach)
    {
      return -EIO;
    }
  if (!g_fake.attached || irq != g_fake.irq ||
      handler != g_fake.handler || argument != g_fake.argument)
    {
      return -ENOENT;
    }
  g_fake.attached = false;
  g_fake.enabled = false;
  g_fake.handler = NULL;
  g_fake.argument = NULL;
  return 0;
}

static int gic_enable(void *context, unsigned int irq)
{
  (void)context;
  event(EVENT_ENABLE);
  if (g_fake.fail_enable || !g_fake.attached || irq != g_fake.irq)
    {
      return -EIO;
    }
  g_fake.enabled = true;
  return 0;
}

static int gic_disable(void *context, unsigned int irq)
{
  (void)context;
  event(EVENT_DISABLE);
  if (g_fake.fail_disable || !g_fake.attached || irq != g_fake.irq)
    {
      return -EIO;
    }
  g_fake.enabled = false;
  return 0;
}

static const struct bcm2835_unicam_irq_gic_ops_s g_gic_ops =
{
  .attach = gic_attach,
  .detach = gic_detach,
  .enable = gic_enable,
  .disable = gic_disable
};

int bcm2835_unicam_device_complete_frame(
  struct bcm2835_unicam_device_s *device,
  struct bcm2835_unicam_frame_s *frame)
{
  assert(device != NULL && frame != NULL);
  g_complete_calls++;
  if (g_complete_ret < 0)
    {
      return g_complete_ret;
    }
  frame->frame_ready = true;
  return 0;
}

static void reset_model(void)
{
  memset(&g_fake, 0, sizeof(g_fake));
  g_fake.ictl = LC_VALUE | ALL_EVENTS;
  g_fake.ista = ALL_EVENTS;
  g_fake.fail_read_index = -1;
  g_fake.fail_write_index = -1;
  g_interrupt = false;
  g_complete_calls = 0;
  g_complete_ret = 0;
  g_notify_calls = 0;
  g_notify_events = 0;
  g_notify_context = NULL;
}

static void initialize_ok(struct bcm2835_unicam_irq_s *session,
                          uint32_t events)
{
  memset(session, 0, sizeof(*session));
  assert(bcm2835_unicam_irq_initialize(
    session, &g_mmio_ops, &g_fake, TEST_BASE, 134u,
    &g_gic_ops, &g_fake, events) == 0);
  assert(session->identity == session && session->ready &&
         !session->attached && !session->active && !session->fault);
}

static int invoke_handler(unsigned int irq)
{
  assert(g_fake.attached && g_fake.handler != NULL);
  return g_fake.handler((int)irq, NULL, g_fake.argument);
}

static void test_initialize_and_lifecycle(void)
{
  static const struct bcm2835_unicam_ops_s incomplete =
    { .read32 = mmio_read };
  static const struct bcm2835_unicam_irq_gic_ops_s bad_gic =
    { .attach = gic_attach };
  struct bcm2835_unicam_irq_s session;

  reset_model();
  memset(&session, 0, sizeof(session));
  assert(bcm2835_unicam_irq_initialize(
    NULL, &g_mmio_ops, &g_fake, TEST_BASE, 134u, &g_gic_ops, &g_fake,
    FE) == -EINVAL);
  assert(bcm2835_unicam_irq_initialize(
    &session, &incomplete, &g_fake, TEST_BASE, 134u, &g_gic_ops, &g_fake,
    FE) == -EINVAL);
  assert(bcm2835_unicam_irq_initialize(
    &session, &g_mmio_ops, &g_fake, TEST_BASE, 134u, &bad_gic, &g_fake,
    FE) == -EINVAL);
  assert(bcm2835_unicam_irq_initialize(
    &session, &g_mmio_ops, &g_fake, 0, 134u, &g_gic_ops, &g_fake,
    FE) == -EINVAL);
  assert(bcm2835_unicam_irq_initialize(
    &session, &g_mmio_ops, &g_fake, TEST_BASE + 1u, 134u,
    &g_gic_ops, &g_fake, FE) == -EINVAL);
  assert(bcm2835_unicam_irq_initialize(
    &session, &g_mmio_ops, &g_fake, TEST_BASE, 0, &g_gic_ops, &g_fake,
    FE) == -EINVAL);
  assert(bcm2835_unicam_irq_initialize(
    &session, &g_mmio_ops, &g_fake, TEST_BASE, 1020u, &g_gic_ops, &g_fake,
    FE) == -EINVAL);
  assert(bcm2835_unicam_irq_initialize(
    &session, &g_mmio_ops, &g_fake, TEST_BASE, 134u, &g_gic_ops, &g_fake,
    0) == -EINVAL);
  assert(bcm2835_unicam_irq_initialize(
    &session, &g_mmio_ops, &g_fake, TEST_BASE, 134u, &g_gic_ops, &g_fake,
    UINT32_C(0x100)) == -EINVAL);
  assert(g_fake.reads == 0u && g_fake.writes == 0u &&
         g_fake.event_count == 0u);

  initialize_ok(&session, FE | IBOB);
  assert(g_fake.reads == 0u && g_fake.writes == 0u &&
         g_fake.event_count == 0u);
  assert(bcm2835_unicam_irq_initialize(
    &session, &g_mmio_ops, &g_fake, TEST_BASE, 134u, &g_gic_ops, &g_fake,
    FE) == -EBUSY);
  assert(bcm2835_unicam_irq_start(&session) == 0);
  assert(session.attached && session.active && !session.fault &&
         g_fake.attached && g_fake.enabled);
  assert(g_fake.ictl == (LC_VALUE | FE | IBOB) && g_fake.ista == 0u);
  assert(g_fake.barriers > 0u && g_fake.event_count == 2u &&
         g_fake.events[0] == EVENT_ATTACH &&
         g_fake.events[1] == EVENT_ENABLE);
  assert(g_fake.irq == 134u && session.saved_ictl ==
         (LC_VALUE | ALL_EVENTS));
  assert(bcm2835_unicam_irq_start(&session) == -EBUSY);
  g_interrupt = true;
  assert(bcm2835_unicam_irq_stop(&session) == -EPERM);
  assert(bcm2835_unicam_irq_start(&session) == -EPERM);
  g_interrupt = false;
  assert(bcm2835_unicam_irq_stop(&session) == 0);
  assert(!session.attached && !session.active && !g_fake.attached &&
         !g_fake.enabled && g_fake.ictl == (LC_VALUE | ALL_EVENTS));
  assert(g_fake.events[g_fake.event_count - 1] == EVENT_DETACH);
  assert(bcm2835_unicam_irq_close(&session) == 0 &&
         session.identity == NULL);
  assert(bcm2835_unicam_irq_close(&session) == -ENODEV);
  g_scenarios++;
}

static void test_handler_and_pending_ownership(void)
{
  struct bcm2835_unicam_irq_s session;

  reset_model();
  initialize_ok(&session, FE);
  assert(bcm2835_unicam_irq_start(&session) == 0);
  g_fake.ista = FE | LIP;
  assert(invoke_handler(134u) == 0);
  assert(g_fake.ista == LIP && session.pending_events == FE &&
         session.observed_events == FE && session.dispatches == 1u);
  g_fake.ista = FE | IBOB;
  assert(invoke_handler(134u) == 0);
  assert(g_fake.ista == IBOB && session.pending_events == FE &&
         session.dispatches == 2u);
  assert(bcm2835_unicam_irq_peek(&session, FE | IBOB) == FE);
  assert(bcm2835_unicam_irq_take(&session, FE) == FE &&
         session.pending_events == 0u);
  assert(bcm2835_unicam_irq_take(&session, ALL_EVENTS) == 0u);

  g_fake.ista = LIP;
  assert(invoke_handler(134u) == -ENOENT);
  assert(session.fault && session.errors == 1u &&
         session.last_error == -ENOENT && !g_fake.enabled);
  assert((g_fake.ictl & ALL_EVENTS) == 0u &&
         (g_fake.ictl & LC_VALUE) == LC_VALUE);
  assert(bcm2835_unicam_irq_stop(&session) == -EUCLEAN);
  assert(bcm2835_unicam_irq_recover_close(&session) == 0);
  assert(session.identity == NULL && !g_fake.attached &&
         !g_fake.enabled && g_fake.ista == 0u);

  reset_model();
  initialize_ok(&session, FE);
  assert(bcm2835_unicam_irq_start(&session) == 0);
  g_fake.ignore_w1c = true;
  g_fake.ista = FE;
  assert(invoke_handler(134u) == -EUCLEAN);
  assert(session.fault && !g_fake.enabled);
  g_fake.ignore_w1c = false;
  assert(bcm2835_unicam_irq_recover_close(&session) == 0);

  reset_model();
  initialize_ok(&session, FE);
  assert(bcm2835_unicam_irq_start(&session) == 0);
  bcm2835_unicam_irq_set_notify(&session, notified, &session);
  g_fake.ista = FE | LIP;
  assert(invoke_handler(134u) == 0);
  assert(g_notify_calls == 1u && g_notify_events == FE &&
         g_notify_context == &session &&
         session.pending_events == FE);
  g_fake.ista = FE;
  assert(invoke_handler(134u) == 0 && g_notify_calls == 2u);
  assert(bcm2835_unicam_irq_take(&session, FE) == FE);
  bcm2835_unicam_irq_set_notify(&session, NULL, &session);
  g_fake.ista = FE;
  assert(invoke_handler(134u) == 0 && g_notify_calls == 2u &&
         session.pending_events == FE);
  assert(bcm2835_unicam_irq_stop(&session) == 0);
  assert(bcm2835_unicam_irq_close(&session) == 0);
  g_scenarios++;
}

static void test_arm_and_runtime_faults(void)
{
  struct bcm2835_unicam_irq_s session;
  unsigned int writes;

  reset_model();
  initialize_ok(&session, FE);
  assert(bcm2835_unicam_irq_arm(&session, FE) == -ENODATA);
  assert(bcm2835_unicam_irq_start(&session) == 0);
  g_fake.ista = FE | IBOB | LIP;
  assert(bcm2835_unicam_irq_arm(&session, FS | IBOB) == 0);
  assert(session.event_mask == (FS | IBOB) && g_fake.enabled);
  assert((g_fake.ictl & ALL_EVENTS) == (FS | IBOB));
  assert((g_fake.ictl & LC_VALUE) == LC_VALUE);
  assert(g_fake.ista == (FE | LIP));
  assert(bcm2835_unicam_irq_arm(&session, 0) == -EINVAL);
  assert(bcm2835_unicam_irq_arm(&session, UINT32_C(0x100)) == -EINVAL);
  assert(session.event_mask == (FS | IBOB) && g_fake.enabled);

  writes = g_fake.writes;
  g_fake.fail_write_index = (int)writes;
  assert(bcm2835_unicam_irq_arm(&session, FE) == -EIO);
  assert(session.fault && !g_fake.enabled);
  g_fake.fail_write_index = -1;
  assert(bcm2835_unicam_irq_recover_close(&session) == 0);

  reset_model();
  initialize_ok(&session, FE);
  assert(bcm2835_unicam_irq_start(&session) == 0);
  assert(invoke_handler(135u) == -EINVAL);
  assert(session.fault && !g_fake.enabled);
  assert(bcm2835_unicam_irq_recover_close(&session) == 0);
  g_scenarios++;
}

static void test_start_stop_failures(void)
{
  struct bcm2835_unicam_irq_s session;

  reset_model();
  g_fake.fail_attach = true;
  initialize_ok(&session, FE);
  assert(bcm2835_unicam_irq_start(&session) == -EIO);
  assert(!session.attached && !session.fault && !g_fake.attached);
  g_fake.fail_attach = false;
  assert(bcm2835_unicam_irq_start(&session) == 0);
  assert(bcm2835_unicam_irq_stop(&session) == 0);

  reset_model();
  initialize_ok(&session, FE);
  g_fake.fail_read_index = 0;
  assert(bcm2835_unicam_irq_start(&session) == -EIO);
  assert(session.fault && session.attached && !session.active &&
         !g_fake.enabled);
  g_fake.fail_read_index = -1;
  assert(bcm2835_unicam_irq_recover_close(&session) == 0);

  reset_model();
  initialize_ok(&session, FE);
  g_fake.fail_enable = true;
  assert(bcm2835_unicam_irq_start(&session) == -EIO);
  assert(session.fault && session.attached && !session.active &&
         !g_fake.enabled);
  g_fake.fail_enable = false;
  assert(bcm2835_unicam_irq_recover_close(&session) == 0);

  reset_model();
  initialize_ok(&session, FE);
  assert(bcm2835_unicam_irq_start(&session) == 0);
  g_fake.fail_disable = true;
  assert(bcm2835_unicam_irq_stop(&session) == -EIO);
  assert(session.fault && session.attached && g_fake.attached);
  assert(bcm2835_unicam_irq_recover_close(&session) == -EIO);
  assert(session.fault && session.attached);
  g_fake.fail_disable = false;
  assert(bcm2835_unicam_irq_recover_close(&session) == 0);
  assert(session.identity == NULL && !g_fake.attached);

  reset_model();
  initialize_ok(&session, FE);
  assert(bcm2835_unicam_irq_start(&session) == 0);
  g_fake.fail_detach = true;
  assert(bcm2835_unicam_irq_stop(&session) == -EIO);
  assert(session.fault && session.attached && g_fake.attached);
  g_fake.fail_detach = false;
  assert(bcm2835_unicam_irq_recover_close(&session) == 0);
  assert(session.identity == NULL && !g_fake.attached);
  g_scenarios++;
}

static void setup_device(struct bcm2835_unicam_device_s *device,
                         struct bcm2835_unicam_irq_s *session)
{
  memset(device, 0, sizeof(*device));
  device->identity = device;
  device->core_ops = &g_mmio_ops;
  device->core_context = &g_fake;
  device->base = TEST_BASE;
  device->ready = true;
  device->prepared = true;
  device->core_initialized = true;
  device->active = true;
  device->core.identity = &device->core;
  device->core.ops = &g_mmio_ops;
  device->core.context = &g_fake;
  device->core.ready = true;
  device->core.active = true;
  device->core.owned = true;
  assert(session->active);
}

static void test_irq_capture_bridge(void)
{
  struct bcm2835_unicam_irq_s session;
  struct bcm2835_unicam_device_s device;
  struct bcm2835_unicam_frame_s frame;

  reset_model();
  initialize_ok(&session, FE | IBOB);
  assert(bcm2835_unicam_irq_start(&session) == 0);
  setup_device(&device, &session);
  assert(bcm2835_unicam_irq_wait_frame(
    NULL, &device, 1, &frame) == -EINVAL);
  assert(bcm2835_unicam_irq_wait_frame(
    &session, NULL, 1, &frame) == -EINVAL);
  assert(bcm2835_unicam_irq_wait_frame(
    &session, &device, 0, &frame) == -EINVAL);
  assert(bcm2835_unicam_irq_wait_frame(
    &session, &device, 1, NULL) == -EINVAL);
  device.core_context = NULL;
  assert(bcm2835_unicam_irq_wait_frame(
    &session, &device, 1, &frame) == -EINVAL);
  device.core_context = &g_fake;
  g_interrupt = true;
  assert(bcm2835_unicam_irq_wait_frame(
    &session, &device, 1, &frame) == -EPERM);
  g_interrupt = false;

  assert(bcm2835_unicam_irq_wait_frame(
    &session, &device, 3, &frame) == -ETIMEDOUT);
  assert(g_fake.relax_calls == 2u && g_complete_calls == 0u);
  device.fault = true;
  assert(bcm2835_unicam_irq_wait_frame(
    &session, &device, 1, &frame) == -EUCLEAN);
  device.fault = false;

  g_complete_ret = -EAGAIN;
  g_fake.ista = FE;
  assert(invoke_handler(134u) == 0);
  assert(bcm2835_unicam_irq_wait_frame(
    &session, &device, 1, &frame) == -ETIMEDOUT);
  assert(g_complete_calls == 1u);

  g_complete_ret = 0;
  g_fake.ista = FE;
  assert(invoke_handler(134u) == 0);
  assert(bcm2835_unicam_irq_wait_frame(
    &session, &device, 1, &frame) == 0);
  assert(frame.frame_ready && g_complete_calls == 2u);
  g_fake.ista = IBOB;
  assert(invoke_handler(134u) == 0);
  assert(bcm2835_unicam_irq_wait_frame(
    &session, &device, 1, &frame) == 0);
  assert(g_complete_calls == 3u);
  g_fake.ista = 0;
  assert(invoke_handler(134u) == -ENOENT);
  assert(session.fault);
  assert(bcm2835_unicam_irq_wait_frame(
    &session, &device, 1, &frame) == -EUCLEAN);
  assert(bcm2835_unicam_irq_recover_close(&session) == 0);
  g_scenarios++;
}

int main(void)
{
  test_initialize_and_lifecycle();
  test_handler_and_pending_ownership();
  test_arm_and_runtime_faults();
  test_start_stop_failures();
  test_irq_capture_bridge();
  printf("BCM2835 Unicam IRQ tests passed: %u scenarios.\n", g_scenarios);
  return 0;
}
