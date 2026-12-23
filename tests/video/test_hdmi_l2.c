/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hdmi_l2.h"

struct model_s
{
  uint32_t status;
  uint32_t mask;
  unsigned int reads;
  unsigned int writes;
  unsigned int barriers;
  int fail_read_at;
  int corrupt_read_at;
  bool fail_write;
  bool fail_after_write;
  bool fail_next_read;
  bool fail_verify_after_write;
};

static struct model_s g_model;

static bool g_interrupt;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static int mread(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &g_model && value != NULL);
  g_model.reads++;
  if (g_model.fail_next_read)
    {
      g_model.fail_next_read = false;
      return -EIO;
    }
  if ((int)g_model.reads == g_model.fail_read_at)
    {
      return -EIO;
    }
  if (offset == BCM2711_HDMI_L2_STATUS)
    {
      *value = g_model.status;
    }
  else if (offset == BCM2711_HDMI_L2_MASK_STATUS)
    {
      *value = g_model.mask;
    }
  else
    {
      assert(false);
    }
  if ((int)g_model.reads == g_model.corrupt_read_at)
    {
      *value ^= 1u;
    }
  return 0;
}

static int mwrite(void *context, unsigned int offset, uint32_t value)
{
  assert(context == &g_model);
  g_model.writes++;
  if (g_model.fail_write)
    {
      return -EIO;
    }
  if (offset == BCM2711_HDMI_L2_CLEAR)
    {
      g_model.status &= ~value;
    }
  else if (offset == BCM2711_HDMI_L2_MASK_SET)
    {
      g_model.mask |= value;
    }
  else if (offset == BCM2711_HDMI_L2_MASK_CLEAR)
    {
      g_model.mask &= ~value;
    }
  else
    {
      assert(false);
    }
  if (g_model.fail_verify_after_write)
    {
      g_model.fail_next_read = true;
      g_model.fail_verify_after_write = false;
    }
  if (g_model.fail_after_write)
    {
      return -EIO;
    }
  return 0;
}

static void mbarrier(void *context)
{
  assert(context == &g_model);
  g_model.barriers++;
}

static const struct bcm2711_hdmi_l2_ops_s g_ops =
{
  mread, mwrite, mbarrier, &g_model
};

static void reset(uint32_t mask, uint32_t status)
{
  memset(&g_model, 0, sizeof(g_model));
  g_model.mask = mask;
  g_model.status = status;
  g_model.fail_read_at = -1;
  g_model.fail_next_read = false;
  g_model.fail_verify_after_write = false;
  g_model.corrupt_read_at = -1;
  g_interrupt = false;
}

static void normal(void)
{
  struct bcm2711_hdmi_l2_s l2;
  struct bcm2711_hdmi_l2_session_s zero;
  struct bcm2711_hdmi_l2_session_s one;

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  memset(&one, 0, sizeof(one));
  reset(0x0000ffffu, 0x000003bfu);
  assert(bcm2711_hdmi_l2_initialize(NULL, &g_ops) == -EINVAL);
  assert(g_model.writes == 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(l2.original_mask == 0xffffu && l2.current_mask == 0xffffu);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 2u) == -EINVAL);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &one, 0u) == -EBUSY);
  assert(bcm2711_hdmi_l2_clear(&zero) == 0);
  assert((g_model.status & 0x3fu) == 0u &&
         (g_model.status & ~0x3fu) == 0x380u);
  assert(bcm2711_hdmi_l2_unmask(&zero) == 0 &&
         g_model.mask == 0xffc0u && !zero.masked);
  assert(bcm2711_hdmi_l2_clear(&zero) == -EPERM);
  assert(bcm2711_hdmi_l2_mask(&zero) == 0 &&
         g_model.mask == 0xffffu && zero.masked);
  g_model.status |= 0x3fu;
  assert(bcm2711_hdmi_l2_stop(&zero) == 0 && (g_model.status & 0x3fu) == 0u);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0x0000ffffu, 0xfc0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &one, 1u) == 0);
  assert(bcm2711_hdmi_l2_clear(&one) == 0);
  assert((g_model.status & 0xfc0u) == 0u &&
         (g_model.status & 0x3fu) == 0u);
  assert(bcm2711_hdmi_l2_unmask(&one) == 0);
  assert(bcm2711_hdmi_l2_mask(&one) == 0);
  assert(bcm2711_hdmi_l2_stop(&one) == 0 && !one.active);
  assert(g_model.mask == 0xffffu);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert(bcm2711_hdmi_l2_stop(&zero) == 0);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);
}

static void isolation_and_drift(void)
{
  struct bcm2711_hdmi_l2_s l2;
  struct bcm2711_hdmi_l2_session_s zero;
  struct bcm2711_hdmi_l2_session_s one;

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  memset(&one, 0, sizeof(one));
  reset(0xffffu, 0xffffffffu);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert((l2.current_mask & 0x3fu) == 0x3fu);
  g_model.mask &= ~0x1000u;
  assert(bcm2711_hdmi_l2_mask(&zero) == -EUCLEAN && l2.fault);
  g_model.mask |= 0x1000u;
  assert(bcm2711_hdmi_l2_recover_close(&zero) == 0 && !l2.fault);
  assert(g_model.mask == 0xffffu);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xffffu, 0xffffffffu);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  g_model.fail_after_write = true;
  assert(bcm2711_hdmi_l2_clear(&zero) == -EIO && l2.fault);
  g_model.fail_after_write = false;
  assert(bcm2711_hdmi_l2_recover_close(&zero) == 0);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xffffu, 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert(bcm2711_hdmi_l2_unmask(&zero) == 0);
  g_model.fail_verify_after_write = true;
  assert(bcm2711_hdmi_l2_mask(&zero) == -EIO && l2.fault);
  assert(bcm2711_hdmi_l2_recover_close(&zero) == 0);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xffffu, 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  g_model.mask &= ~0x1000u;
  assert(bcm2711_hdmi_l2_mask(&zero) == -EUCLEAN && l2.fault);
  g_model.mask |= 0x1000u;
  assert(bcm2711_hdmi_l2_recover_close(&zero) == 0);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);
}

static void bad_initial_state_and_interrupt(void)
{
  struct bcm2711_hdmi_l2_s l2;
  struct bcm2711_hdmi_l2_session_s zero;

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xfffeu, 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == -EBUSY);
  assert(bcm2711_hdmi_l2_acquire(&l2, NULL, 0u) == -EINVAL);
}

static int g_gic_attached;
static int g_gic_enabled;
static unsigned int g_gic_attach_calls;
static unsigned int g_gic_detach_calls;
static unsigned int g_gic_enable_calls;
static unsigned int g_gic_disable_calls;
static int g_dispatch_count;
static uint32_t g_last_pending;
static bool g_fail_attach;
static bool g_fail_enable;
static bool g_fail_disable;
static bool g_fail_detach;
static int (*g_handler)(int, void *, void *);
static void *g_handler_argument;

static int g_attach(void *context, unsigned int irq,
                    int (*handler)(int, void *, void *), void *argument)
{
  (void)context; (void)handler; (void)argument;
  assert(irq == 128u);
  g_gic_attach_calls++;
  if (g_fail_attach)
    {
      g_fail_attach = false;
      return -EIO;
    }
  assert(!g_gic_attached);
  g_gic_attached = 1;
  g_handler = handler;
  g_handler_argument = argument;
  return 0;
}
static int g_detach(void *context, unsigned int irq,
                    int (*handler)(int, void *, void *), void *argument)
{
  (void)context; (void)handler; (void)argument;
  assert(irq == 128u);
  g_gic_detach_calls++;
  if (g_fail_detach)
    {
      g_fail_detach = false;
      return -EIO;
    }
  assert(g_gic_attached);
  g_gic_attached = 0;
  return 0;
}
static int g_enable(void *context, unsigned int irq)
{
  (void)context;
  assert(irq == 128u);
  g_gic_enable_calls++;
  if (g_fail_enable)
    {
      g_fail_enable = false;
      return -EIO;
    }
  g_gic_enabled = 1;
  return 0;
}
static int g_disable(void *context, unsigned int irq)
{
  (void)context;
  assert(irq == 128u);
  g_gic_disable_calls++;
  if (g_fail_disable)
    {
      g_fail_disable = false;
      return -EIO;
    }
  g_gic_enabled = 0;
  return 0;
}
static int g_dispatch(void *context, uint32_t pending)
{
  (void)context;
  g_last_pending = pending;
  assert((pending & ~0x3fu) == 0u);
  g_dispatch_count++;
  return 0;
}
static const struct bcm2711_hdmi_l2_gic_ops_s g_gic_ops =
{
  g_attach, g_detach, g_enable, g_disable
};

static void parent(void)
{
  struct bcm2711_hdmi_l2_s l2;
  struct bcm2711_hdmi_l2_session_s zero;

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xffffffffu, 0u);
  g_gic_attached = g_gic_enabled = 0;
  g_gic_attach_calls = g_gic_detach_calls = 0;
  g_gic_enable_calls = g_gic_disable_calls = 0;
  g_dispatch_count = 0;
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert(bcm2711_hdmi_l2_set_dispatch(&zero, g_dispatch, NULL) == 0);
  assert(bcm2711_hdmi_l2_parent_attach(&l2, &g_gic_ops, NULL) == 0);
  assert(g_gic_attach_calls == 1u && g_gic_attached);
  assert(bcm2711_hdmi_l2_parent_enable(&l2) == -EINVAL);
  assert(bcm2711_hdmi_l2_unmask(&zero) == 0);
  assert(bcm2711_hdmi_l2_parent_enable(&l2) == 0 && g_gic_enabled);
  assert(bcm2711_hdmi_l2_parent_detach(&l2) == -EBUSY);
  g_model.status |= 1u;
  assert(bcm2711_hdmi_l2_clear(&zero) == -EBUSY);
  assert((g_model.status & 1u) != 0u);
  assert(bcm2711_hdmi_l2_parent_disable(&l2) == 0 && !g_gic_enabled);
  assert(bcm2711_hdmi_l2_parent_detach(&l2) == 0 && !g_gic_attached);
  assert(bcm2711_hdmi_l2_stop(&zero) == 0);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);
  assert(g_gic_detach_calls == 1u);
}

static void parent_attach_requires_all_masked(void)
{
  struct bcm2711_hdmi_l2_s l2;

  memset(&l2, 0, sizeof(l2));
  reset(0xfffffffeu, 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_parent_attach(&l2, &g_gic_ops, NULL) == -EBUSY);
  assert(!l2.parent_attached && !l2.fault);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);
}

static void parent_isr_dispatch(void)
{
  struct bcm2711_hdmi_l2_s l2;
  struct bcm2711_hdmi_l2_session_s zero;
  struct bcm2711_hdmi_l2_session_s one;

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  memset(&one, 0, sizeof(one));
  reset(0xffffffffu, 0xfc1u);
  g_gic_attached = g_gic_enabled = 0;
  g_gic_attach_calls = g_gic_detach_calls = 0;
  g_gic_enable_calls = g_gic_disable_calls = 0;
  g_dispatch_count = 0;
  g_last_pending = 0u;
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &one, 1u) == 0);
  assert(bcm2711_hdmi_l2_set_dispatch(&zero, g_dispatch, NULL) == 0);
  assert(bcm2711_hdmi_l2_set_dispatch(&one, g_dispatch, NULL) == 0);
  assert(bcm2711_hdmi_l2_parent_attach(&l2, &g_gic_ops, NULL) == 0);
  assert(bcm2711_hdmi_l2_unmask(&zero) == 0);
  assert(bcm2711_hdmi_l2_parent_enable(&l2) == 0);
  g_model.status |= 0x400u;
  assert(g_handler != NULL && g_handler_argument == &l2);
  assert(g_handler(128, NULL, g_handler_argument) == 0);
  assert(g_dispatch_count == 1 && g_last_pending == 0x1u);
  assert((g_model.status & 0x3fu) == 0u);
  assert((g_model.status & 0xfc0u) == 0xfc0u);
  assert(bcm2711_hdmi_l2_parent_disable(&l2) == 0);
  assert(bcm2711_hdmi_l2_parent_detach(&l2) == 0);
  assert(bcm2711_hdmi_l2_stop(&zero) == 0);
  assert(bcm2711_hdmi_l2_stop(&one) == 0);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);
}

static void parent_mask_drift(void)
{
  struct bcm2711_hdmi_l2_s l2;
  struct bcm2711_hdmi_l2_session_s zero;

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xffffffffu, 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert(bcm2711_hdmi_l2_set_dispatch(&zero, g_dispatch, NULL) == 0);
  assert(bcm2711_hdmi_l2_parent_attach(&l2, &g_gic_ops, NULL) == 0);
  assert(bcm2711_hdmi_l2_unmask(&zero) == 0);
  g_model.mask ^= 1u;
  assert(bcm2711_hdmi_l2_parent_enable(&l2) == -EUCLEAN && l2.fault);
  g_model.mask ^= 1u;
  assert(bcm2711_hdmi_l2_parent_recover_close(&l2) == 0);
  assert(!l2.parent_attached && !l2.fault);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);
}

static void parent_failures(void)
{
  struct bcm2711_hdmi_l2_s l2;
  struct bcm2711_hdmi_l2_session_s zero;

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xffffffffu, 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert(bcm2711_hdmi_l2_set_dispatch(&zero, g_dispatch, NULL) == 0);
  g_fail_attach = true;
  assert(bcm2711_hdmi_l2_parent_attach(&l2, &g_gic_ops, NULL) == -EIO);
  assert(!l2.parent_attached && !l2.fault);
  assert(bcm2711_hdmi_l2_parent_attach(&l2, &g_gic_ops, NULL) == 0);
  assert(bcm2711_hdmi_l2_unmask(&zero) == 0);
  g_fail_enable = true;
  assert(bcm2711_hdmi_l2_parent_enable(&l2) == -EIO && l2.fault);
  assert(bcm2711_hdmi_l2_parent_recover_close(&l2) == 0);
  assert(!l2.parent_attached && !l2.fault && !zero.active);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xffffffffu, 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert(bcm2711_hdmi_l2_set_dispatch(&zero, g_dispatch, NULL) == 0);
  assert(bcm2711_hdmi_l2_parent_attach(&l2, &g_gic_ops, NULL) == 0);
  assert(bcm2711_hdmi_l2_unmask(&zero) == 0);
  assert(bcm2711_hdmi_l2_parent_enable(&l2) == 0);
  g_fail_disable = true;
  assert(bcm2711_hdmi_l2_parent_disable(&l2) == -EIO && l2.fault);
  assert(bcm2711_hdmi_l2_parent_recover_close(&l2) == 0);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xffffffffu, 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert(bcm2711_hdmi_l2_set_dispatch(&zero, g_dispatch, NULL) == 0);
  assert(bcm2711_hdmi_l2_parent_attach(&l2, &g_gic_ops, NULL) == 0);
  g_fail_detach = true;
  assert(bcm2711_hdmi_l2_parent_detach(&l2) == -EIO && l2.fault);
  assert(bcm2711_hdmi_l2_parent_recover_close(&l2) == 0);
  assert(!zero.active && !l2.parent_attached);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);
}

int main(void)
{
  normal();
  isolation_and_drift();
  bad_initial_state_and_interrupt();
  parent();
  parent_attach_requires_all_masked();
  parent_isr_dispatch();
  parent_failures();
  parent_mask_drift();
  puts("BCM2711 HDMI L2 tests passed.");
  return 0;
}
