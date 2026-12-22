/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"

#include "drivers/gpu/bcm2711_dsi_irq.h"

#define BASE0 UINT32_C(0x7e209000)
#define BASE1 UINT32_C(0x7e700000)
#define REGS  0x90u

static uint32_t g_regs[REGS / sizeof(uint32_t)];
static uintptr_t g_base;
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_delays;
static bool g_busy;
static uint32_t g_fail_read_offset;
static uint32_t g_fail_write_offset;

static bool g_attached;
static bool g_enabled;
static unsigned int g_attach_calls;
static unsigned int g_detach_calls;
static unsigned int g_enable_calls;
static unsigned int g_disable_calls;
static bool g_fail_attach;
static bool g_fail_detach;
static bool g_fail_enable;
static bcm2711_dsi_irq_handler_t g_handler;
static void *g_handler_argument;
static unsigned int g_irq;
static uint32_t g_notified;
static unsigned int g_notify_calls;

static int mock_read(void *context, uintptr_t base, uint32_t offset,
                     uint32_t *value)
{
  assert(context == (void *)0x1234 && (offset & 3u) == 0u &&
         offset + 4u <= sizeof(g_regs));
  g_reads++;
  if (g_fail_read_offset != 0u && offset == g_fail_read_offset)
    {
      return -EIO;
    }
  *value = base == g_base ? g_regs[offset / 4u] : UINT32_MAX;
  return 0;
}

static int mock_write(void *context, uintptr_t base, uint32_t offset,
                      uint32_t value)
{
  uint32_t stat_offset;
  uint32_t done_mask;

  assert(context == (void *)0x1234 && (offset & 3u) == 0u &&
         offset + 4u <= sizeof(g_regs));
  g_writes++;
  if (base != g_base ||
      (g_fail_write_offset != 0u && offset == g_fail_write_offset))
    {
      return -EIO;
    }
  stat_offset = g_base == BASE1 ? 0x30u : 0x24u;
  if (offset == stat_offset)
    {
      g_regs[offset / 4u] &= ~value;
    }
  else
    {
      g_regs[offset / 4u] = value;
    }
  done_mask = g_base == BASE1 ? (UINT32_C(1) << 1) :
                                (UINT32_C(1) << 23);
  if (offset == 0x04u && (value & 1u) != 0u)
    {
      g_regs[stat_offset / 4u] |= done_mask;
    }
  return 0;
}

static void mock_barrier(void *context)
{
  assert(context == (void *)0x1234);
}

static int mock_delay(void *context, unsigned int microseconds)
{
  assert(context == (void *)0x1234);
  assert(microseconds == 1u || microseconds == 1000u);
  g_delays++;
  return 0;
}

static int gic_attach(void *context, unsigned int irq,
                      bcm2711_dsi_irq_handler_t handler, void *argument)
{
  assert(context == (void *)0x5678);
  g_attach_calls++;
  if (g_fail_attach)
    {
      return -EIO;
    }
  assert(!g_attached);
  g_attached = true;
  g_handler = handler;
  g_handler_argument = argument;
  g_irq = irq;
  return 0;
}

static int gic_detach(void *context, unsigned int irq,
                      bcm2711_dsi_irq_handler_t handler, void *argument)
{
  assert(context == (void *)0x5678);
  g_detach_calls++;
  if (g_fail_detach)
    {
      return -EIO;
    }
  assert(g_attached && handler == g_handler && argument == g_handler_argument &&
         irq == g_irq);
  g_attached = false;
  g_enabled = false;
  g_handler = NULL;
  g_handler_argument = NULL;
  return 0;
}

static int gic_enable(void *context, unsigned int irq)
{
  assert(context == (void *)0x5678);
  g_enable_calls++;
  if (g_fail_enable)
    {
      return -EIO;
    }
  assert(g_attached && irq == g_irq);
  g_enabled = true;
  return 0;
}

static int gic_disable(void *context, unsigned int irq)
{
  assert(context == (void *)0x5678);
  g_disable_calls++;
  assert(g_attached && irq == g_irq);
  g_enabled = false;
  return 0;
}

static const struct bcm2711_dsi_irq_gic_ops_s g_gic_ops =
{
  gic_attach, gic_detach, gic_enable, gic_disable
};

bool up_interrupt_context(void)
{
  return g_busy;
}

static void notify_error(void *context, uint32_t errors)
{
  assert(context == (void *)0x9abc);
  g_notified = errors;
  g_notify_calls++;
}

static void model_reset(uintptr_t base)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_base = base;
  g_reads = g_writes = g_delays = 0u;
  g_busy = false;
  g_fail_read_offset = 0u;
  g_fail_write_offset = 0u;
  g_attached = false;
  g_enabled = false;
  g_attach_calls = g_detach_calls = 0u;
  g_enable_calls = g_disable_calls = 0u;
  g_fail_attach = false;
  g_fail_detach = false;
  g_fail_enable = false;
  g_handler = NULL;
  g_handler_argument = NULL;
  g_irq = 0u;
  g_notified = 0u;
  g_notify_calls = 0u;
}

static void dsi_start(struct bcm2711_dsi_s *dsi, bool dsi1)
{
  struct bcm2711_dsi_ops_s ops =
    { mock_read, mock_write, mock_barrier, mock_delay, (void *)0x1234 };
  struct bcm2711_dsi_config_s config =
    { dsi1 ? BCM2711_DSI1 : BCM2711_DSI0,
      BCM2711_DSI_FORMAT_RGB888, 4u, false };

  memset(dsi, 0, sizeof(*dsi));
  assert(bcm2711_dsi_initialize(dsi, &ops, g_base, &config) == 0);
  g_regs[(dsi1 ? 0x8cu : 0x74u) / 4u] = BCM2711_DSI_ID_VALUE;
  assert(bcm2711_dsi_identify(dsi) == 0);
  assert(bcm2711_dsi_start(dsi, 500000000u) == 0 && dsi->active);
}

static int raise_irq(int irq)
{
  assert(g_handler != NULL);
  return g_handler(irq, (void *)0x77, g_handler_argument);
}

static void test_initialize_and_success(void)
{
  struct bcm2711_dsi_s dsi;
  struct bcm2711_dsi_irq_s session = { 0 };

  model_reset(BASE0);
  dsi_start(&dsi, false);
  assert(bcm2711_dsi_irq_initialize(NULL, &dsi, 132u, &g_gic_ops,
                                    (void *)0x5678) == -EINVAL);
  assert(bcm2711_dsi_irq_initialize(&session, NULL, 132u, &g_gic_ops,
                                    (void *)0x5678) == -EINVAL);
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 0u, &g_gic_ops,
                                    (void *)0x5678) == -EINVAL);
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 132u, NULL,
                                    (void *)0x5678) == -EINVAL);
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 132u, &g_gic_ops,
                                    (void *)0x5678) == 0);
  assert(session.owned_errors == BCM2711_DSI_IRQ0_ERRORS &&
         session.timeout_errors == BCM2711_DSI_IRQ0_TIMEOUTS &&
         !session.attached && !g_attached && !dsi.interrupt_owner &&
         g_attach_calls == 0u);
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 132u, &g_gic_ops,
                                    (void *)0x5678) == -EBUSY);

  g_regs[0x28u / 4u] = UINT32_C(0x12345678);
  g_regs[0x24u / 4u] = BCM2711_DSI_IRQ0_ERRORS | 1u;
  assert(bcm2711_dsi_irq_start(&session) == 0);
  assert(session.saved_inten == UINT32_C(0x12345678) &&
         session.active && session.attached && dsi.interrupt_owner == &session &&
         g_regs[0x28u / 4u] == BCM2711_DSI_IRQ0_ERRORS &&
         g_regs[0x24u / 4u] == 1u && g_enabled);
  assert(g_attach_calls == 1u && g_disable_calls == 1u &&
         g_enable_calls == 1u);

  unsigned int writes = g_writes;
  assert(bcm2711_dsi_dcs_write(&dsi, 0u, true, 0x11u, NULL, 0u) == -EBUSY &&
         g_writes == writes);
  assert(bcm2711_dsi_stop(&dsi) == -EBUSY);
  assert(bcm2711_dsi_uninitialize(&dsi) == -EBUSY);
  assert(bcm2711_dsi_recover_close(&dsi) == -EBUSY);

  bcm2711_dsi_irq_set_notify(&session, notify_error, (void *)0x9abc);
  assert(bcm2711_dsi_irq_stop(&session) == 0);
  assert(!session.active && !session.attached && dsi.interrupt_owner == NULL &&
         g_regs[0x28u / 4u] == UINT32_C(0x12345678) &&
         g_regs[0x24u / 4u] == 1u && !g_attached && !g_enabled);
  assert(bcm2711_dsi_irq_stop(&session) == 0);
  assert(bcm2711_dsi_dcs_write(&dsi, 0u, true, 0x11u, NULL, 0u) == 0);
  assert(bcm2711_dsi_stop(&dsi) == 0);
  assert(bcm2711_dsi_irq_close(&session) == 0 && session.identity == NULL);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);

  assert(bcm2711_dsi_uninitialize(&dsi) == -ENODEV);
}

static void test_interrupt_error_and_recovery(void)
{
  struct bcm2711_dsi_s dsi;
  struct bcm2711_dsi_irq_s session = { 0 };
  uint32_t error = UINT32_C(1) << 7;

  model_reset(BASE0);
  dsi_start(&dsi, false);
  g_regs[0x28u / 4u] = UINT32_C(0x7f8);
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 132u, &g_gic_ops,
                                    (void *)0x5678) == 0);
  bcm2711_dsi_irq_set_notify(&session, notify_error, (void *)0x9abc);
  assert(bcm2711_dsi_irq_start(&session) == 0);
  g_regs[0x24u / 4u] = error | 1u;
  assert(raise_irq(132) == -ETIMEDOUT);
  assert(!g_enabled && session.fault && dsi.fault &&
         dsi.last_error == -ETIMEDOUT && session.pending_errors == error &&
         session.observed_errors == error && g_notified == error &&
         g_notify_calls == 1u && g_regs[0x24u / 4u] == 1u &&
         g_regs[0x28u / 4u] == BCM2711_DSI_IRQ0_ERRORS);
  assert(bcm2711_dsi_irq_peek(&session, error) == error);
  assert(bcm2711_dsi_irq_take(&session, error) == error &&
         session.pending_errors == 0u &&
         bcm2711_dsi_irq_take(&session, error) == 0u);
  assert(bcm2711_dsi_irq_stop(&session) == -EUCLEAN);
  assert(bcm2711_dsi_irq_close(&session) == -EUCLEAN);
  assert(bcm2711_dsi_recover_close(&dsi) == -EBUSY);
  assert(bcm2711_dsi_irq_recover_close(&session) == 0);
  assert(session.identity == NULL && dsi.interrupt_owner == NULL &&
         !g_attached && !g_enabled && g_regs[0x28u / 4u] == 0u &&
         g_regs[0x24u / 4u] == 1u);
  assert(bcm2711_dsi_recover_close(&dsi) == 0 && !dsi.fault &&
         !dsi.active);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);
}

static void test_dsi1_and_error_classes(void)
{
  struct bcm2711_dsi_s dsi;
  struct bcm2711_dsi_irq_s session = { 0 };

  model_reset(BASE1);
  dsi_start(&dsi, true);
  g_regs[0x34u / 4u] = UINT32_C(0x11111111);
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 140u, &g_gic_ops,
                                    (void *)0x5678) == 0);
  assert(session.owned_errors == BCM2711_DSI_IRQ1_ERRORS &&
         session.timeout_errors == BCM2711_DSI_IRQ1_TIMEOUTS);
  assert(bcm2711_dsi_irq_start(&session) == 0 &&
         g_regs[0x34u / 4u] == BCM2711_DSI_IRQ1_ERRORS);
  g_regs[0x30u / 4u] = UINT32_C(1) << 10;
  assert(raise_irq(140) == -ETIMEDOUT);
  assert(bcm2711_dsi_irq_recover_close(&session) == 0);
  assert(bcm2711_dsi_recover_close(&dsi) == 0);
  assert(bcm2711_dsi_start(&dsi, 500000000u) == 0);
  g_regs[0x34u / 4u] = UINT32_C(0x11111111);
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 140u, &g_gic_ops,
                                    (void *)0x5678) == 0);
  assert(bcm2711_dsi_irq_start(&session) == 0);
  g_regs[0x30u / 4u] = UINT32_C(1) << 22;
  assert(raise_irq(140) == -EIO && session.pending_errors ==
         (UINT32_C(1) << 22));
  assert(bcm2711_dsi_irq_recover_close(&session) == 0);
  assert(bcm2711_dsi_recover_close(&dsi) == 0);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);
}

static void test_failures(void)
{
  struct bcm2711_dsi_s dsi;
  struct bcm2711_dsi_irq_s session = { 0 };

  model_reset(BASE0);
  dsi_start(&dsi, false);
  g_fail_attach = true;
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 132u, &g_gic_ops,
                                    (void *)0x5678) == 0);
  assert(bcm2711_dsi_irq_start(&session) == -EIO);
  assert(session.fault && !session.attached && dsi.interrupt_owner == NULL);
  g_fail_attach = false;
  assert(bcm2711_dsi_irq_recover_close(&session) == 0);
  assert(bcm2711_dsi_stop(&dsi) == 0);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);

  model_reset(BASE0);
  dsi_start(&dsi, false);
  g_regs[0x28u / 4u] = UINT32_C(0x55aa0000);
  g_fail_enable = true;
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 132u, &g_gic_ops,
                                    (void *)0x5678) == 0);
  assert(bcm2711_dsi_irq_start(&session) == -EIO);
  assert(session.fault && session.attached && dsi.interrupt_owner == &session &&
         !g_enabled);
  g_fail_enable = false;
  assert(bcm2711_dsi_irq_recover_close(&session) == 0);
  assert(dsi.interrupt_owner == NULL && !g_attached);
  assert(bcm2711_dsi_stop(&dsi) == 0);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);

  model_reset(BASE0);
  dsi_start(&dsi, false);
  g_regs[0x28u / 4u] = UINT32_C(0x7f8);
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 132u, &g_gic_ops,
                                    (void *)0x5678) == 0);
  assert(bcm2711_dsi_irq_start(&session) == 0);
  g_regs[0x28u / 4u] = 0u;
  assert(bcm2711_dsi_irq_stop(&session) == -EUCLEAN);
  assert(session.fault && dsi.interrupt_owner == &session);
  assert(bcm2711_dsi_irq_recover_close(&session) == 0);
  assert(bcm2711_dsi_stop(&dsi) == 0);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);

  model_reset(BASE0);
  dsi_start(&dsi, false);
  g_regs[0x28u / 4u] = UINT32_C(0x7f8);
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 132u, &g_gic_ops,
                                    (void *)0x5678) == 0);
  assert(bcm2711_dsi_irq_start(&session) == 0);
  g_regs[0x24u / 4u] = UINT32_C(1) << 7;
  assert(bcm2711_dsi_irq_stop(&session) == -EIO);
  assert(session.fault && dsi.interrupt_owner == &session &&
         dsi.fault && g_regs[0x24u / 4u] == 0u);
  assert(bcm2711_dsi_irq_recover_close(&session) == 0);
  assert(bcm2711_dsi_stop(&dsi) == -EUCLEAN);
  assert(bcm2711_dsi_recover_close(&dsi) == 0);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);

  model_reset(BASE0);
  dsi_start(&dsi, false);
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 132u, &g_gic_ops,
                                    (void *)0x5678) == 0);
  assert(bcm2711_dsi_irq_start(&session) == 0);
  g_regs[0x24u / 4u] = 0u;
  assert(raise_irq(132) == -ENOENT && session.fault && !dsi.fault);
  assert(bcm2711_dsi_irq_recover_close(&session) == 0);
  assert(bcm2711_dsi_stop(&dsi) == 0);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);

  model_reset(BASE0);
  dsi_start(&dsi, false);
  g_regs[0x28u / 4u] = UINT32_C(0x7f8);
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 132u, &g_gic_ops,
                                    (void *)0x5678) == 0);
  assert(bcm2711_dsi_irq_start(&session) == 0);
  g_fail_write_offset = 0x24u;
  g_regs[0x24u / 4u] = UINT32_C(1) << 7;
  assert(raise_irq(132) == -EIO && session.fault && dsi.fault);
  g_fail_write_offset = 0u;
  assert(bcm2711_dsi_irq_recover_close(&session) == 0);
  assert(bcm2711_dsi_recover_close(&dsi) == 0);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);
}

static void test_guards(void)
{
  struct bcm2711_dsi_s dsi;
  struct bcm2711_dsi_irq_s session = { 0 };

  model_reset(BASE0);
  dsi_start(&dsi, false);
  assert(bcm2711_dsi_irq_initialize(&session, &dsi, 132u, &g_gic_ops,
                                    (void *)0x5678) == 0);
  g_busy = true;
  assert(bcm2711_dsi_irq_start(&session) == -EPERM);
  assert(bcm2711_dsi_irq_stop(&session) == -EPERM);
  assert(bcm2711_dsi_irq_close(&session) == -EPERM);
  assert(bcm2711_dsi_irq_recover_close(&session) == -EPERM);
  assert(g_attach_calls == 0u && !session.fault);
  g_busy = false;
  assert(bcm2711_dsi_irq_start(&session) == 0);
  assert(raise_irq(140) == -EINVAL && session.fault && !dsi.fault);
  assert(bcm2711_dsi_irq_recover_close(&session) == 0);
  assert(bcm2711_dsi_stop(&dsi) == 0);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);
}

int main(void)
{
  test_initialize_and_success();
  test_interrupt_error_and_recovery();
  test_dsi1_and_error_classes();
  test_failures();
  test_guards();

  puts("BCM2711 DSI interrupt owner tests passed.");
  return 0;
}
