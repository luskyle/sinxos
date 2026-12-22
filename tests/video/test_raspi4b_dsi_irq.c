/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/arm64/arm64_arch.h"

#include "raspi4b_dsi_irq.h"

enum event_e
{
  EV_ATTACH,
  EV_DISABLE,
  EV_ENABLE,
  EV_DETACH
};

static unsigned int g_events[16];
static unsigned int g_event_count;
static bool g_attached;
static bool g_enabled;
static bool g_fail_attach;
static unsigned int g_irq;
static bcm2711_dsi_irq_handler_t g_handler;
static void *g_argument;
static uint32_t g_regs[0x90u / sizeof(uint32_t)];
static uint32_t g_notified;

static void event(enum event_e value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = value;
}

bool up_interrupt_context(void)
{
  return false;
}

int irq_attach_exclusive(int irq, int (*handler)(int, void *, void *),
                         void *argument)
{
  event(EV_ATTACH);
  if (g_fail_attach)
    {
      return -EIO;
    }
  assert(!g_attached);
  g_attached = true;
  g_irq = (unsigned int)irq;
  g_handler = handler;
  g_argument = argument;
  return 0;
}

int irq_detach_exclusive(int irq, int (*handler)(int, void *, void *),
                         void *argument)
{
  event(EV_DETACH);
  assert(g_attached && g_irq == (unsigned int)irq &&
         g_handler == handler && g_argument == argument);
  g_attached = false;
  g_enabled = false;
  return 0;
}

void up_enable_irq(int irq)
{
  event(EV_ENABLE);
  assert(g_attached && g_irq == (unsigned int)irq);
  g_enabled = true;
}

void up_disable_irq(int irq)
{
  event(EV_DISABLE);
  assert(g_attached && g_irq == (unsigned int)irq);
  g_enabled = false;
}

static int mock_read(void *context, uintptr_t base, uint32_t offset,
                     uint32_t *value)
{
  (void)context;
  (void)base;
  assert((offset & 3u) == 0u && offset + 4u <= sizeof(g_regs));
  *value = g_regs[offset / 4u];
  return 0;
}

static int mock_write(void *context, uintptr_t base, uint32_t offset,
                      uint32_t value)
{
  (void)context;
  (void)base;
  assert((offset & 3u) == 0u && offset + 4u <= sizeof(g_regs));
  if (offset == 0x24u || offset == 0x30u)
    {
      g_regs[offset / 4u] &= ~value;
    }
  else
    {
      g_regs[offset / 4u] = value;
    }
  return 0;
}

static void mock_barrier(void *context)
{
  (void)context;
}

static int mock_delay(void *context, unsigned int microseconds)
{
  (void)context;
  (void)microseconds;
  return 0;
}

static const struct bcm2711_dsi_ops_s g_ops =
{
  mock_read, mock_write, mock_barrier, mock_delay, (void *)0x1234
};

static void notify(void *context, uint32_t errors)
{
  assert(context == (void *)0x5678);
  g_notified = errors;
}

static void model_reset(void)
{
  memset(g_events, 0, sizeof(g_events));
  memset(g_regs, 0, sizeof(g_regs));
  g_event_count = 0u;
  g_attached = false;
  g_enabled = false;
  g_fail_attach = false;
  g_irq = 0u;
  g_handler = NULL;
  g_argument = NULL;
  g_notified = 0u;
}

static void session_init(struct raspi4b_dsi_s *session, unsigned int index)
{
  struct bcm2711_dsi_config_s config =
    { index == 0u ? BCM2711_DSI0 : BCM2711_DSI1,
      BCM2711_DSI_FORMAT_RGB888, 4u, index == 1u };
  uintptr_t base = index == 0u ? UINT32_C(0x7e209000) :
                                  UINT32_C(0x7e700000);

  memset(session, 0, sizeof(*session));
  assert(bcm2711_dsi_initialize(&session->native.controller, &g_ops, base,
                                &config) == 0);
  session->native.controller.identified = true;
  session->native.controller.active = true;
  session->native.identity = &session->native;
  session->native.ready = true;
  session->native.base = base;
  session->native.irq = index == 0u ? 132u : 140u;
  session->identity = session;
  session->ready = true;
  session->dsi_index = index;
  session->irq = session->native.irq;
}

static void test_binding_and_order(void)
{
  struct raspi4b_dsi_s session;
  struct raspi4b_dsi_irq_s binding = { 0 };

  model_reset();
  session_init(&session, 0u);
  assert(raspi4b_dsi_irq_initialize(NULL, &session) == -EINVAL);
  assert(raspi4b_dsi_irq_initialize(&binding, NULL) == -EINVAL);
  session.ready = false;
  assert(raspi4b_dsi_irq_initialize(&binding, &session) == -EINVAL);
  session.ready = true;
  session.native.controller.base++;
  assert(raspi4b_dsi_irq_initialize(&binding, &session) == -EINVAL);
  session.native.controller.base--;
  session.irq = 140u;
  assert(raspi4b_dsi_irq_initialize(&binding, &session) == -EINVAL);
  session.irq = 132u;
  assert(raspi4b_dsi_irq_initialize(&binding, &session) == 0 &&
         binding.irq.owned_errors == BCM2711_DSI_IRQ0_ERRORS &&
         g_event_count == 0u && !g_attached);
  assert(raspi4b_dsi_irq_initialize(&binding, &session) == -EBUSY);
  assert(raspi4b_dsi_irq_start(NULL) == -ENODEV);
  assert(raspi4b_dsi_irq_stop(NULL) == -ENODEV);
  assert(raspi4b_dsi_irq_close(NULL) == -ENODEV);

  session.native.controller.interrupt_owner = NULL;
  g_regs[0x28u / 4u] = UINT32_C(0x13572468);
  assert(raspi4b_dsi_irq_start(&binding) == 0);
  assert(g_attached && g_enabled && g_irq == 132u &&
         g_event_count == 3u);
  assert(g_events[0] == EV_ATTACH && g_events[1] == EV_DISABLE &&
         g_events[2] == EV_ENABLE);
  assert(g_regs[0x28u / 4u] == BCM2711_DSI_IRQ0_ERRORS &&
         session.native.controller.interrupt_owner == &binding.irq);

  g_regs[0x24u / 4u] = UINT32_C(1) << 7;
  raspi4b_dsi_irq_set_notify(&binding, notify, (void *)0x5678);
  assert(g_handler(132, NULL, g_argument) == -ETIMEDOUT &&
         !g_enabled && g_notified == (UINT32_C(1) << 7));
  assert(raspi4b_dsi_irq_peek(&binding, BCM2711_DSI_IRQ0_ERRORS) ==
         (UINT32_C(1) << 7));
  assert(raspi4b_dsi_irq_take(&binding, BCM2711_DSI_IRQ0_ERRORS) ==
         (UINT32_C(1) << 7));
  assert(raspi4b_dsi_irq_recover_close(&binding) == 0 &&
         binding.irq.identity == NULL &&
         session.native.controller.interrupt_owner == NULL && !g_attached);

  model_reset();
  session_init(&session, 1u);
  assert(raspi4b_dsi_irq_initialize(&binding, &session) == 0);
  g_regs[0x34u / 4u] = UINT32_C(0x11111111);
  assert(raspi4b_dsi_irq_start(&binding) == 0 && g_irq == 140u &&
         g_regs[0x34u / 4u] == BCM2711_DSI_IRQ1_ERRORS);
  g_event_count = 0u;
  assert(raspi4b_dsi_irq_stop(&binding) == 0);
  assert(g_event_count == 2u && g_events[0] == EV_DISABLE &&
         g_events[1] == EV_DETACH && !g_attached);
  assert(g_regs[0x34u / 4u] == UINT32_C(0x11111111) &&
         session.native.controller.interrupt_owner == NULL);
  assert(raspi4b_dsi_irq_close(&binding) == 0 &&
         binding.irq.identity == NULL);
}

static void test_attach_failure(void)
{
  struct raspi4b_dsi_s session;
  struct raspi4b_dsi_irq_s binding = { 0 };

  model_reset();
  session_init(&session, 0u);
  assert(raspi4b_dsi_irq_initialize(&binding, &session) == 0);
  g_fail_attach = true;
  assert(raspi4b_dsi_irq_start(&binding) == -EIO);
  assert(binding.irq.fault && !binding.irq.attached &&
         session.native.controller.interrupt_owner == NULL);
  g_fail_attach = false;
  assert(raspi4b_dsi_irq_recover_close(&binding) == 0 && !g_attached);
}

int main(void)
{
  test_binding_and_order();
  test_attach_failure();

  puts("Raspberry Pi 4B DSI IRQ binding tests passed.");
  return 0;
}
