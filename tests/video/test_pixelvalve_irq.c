/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_pixelvalve_irq.h"

#define PORTS BCM2711_PIXELVALVE_IRQ_PORTS
#define INTEN 0x24u
#define INTSTAT 0x28u

static uint32_t g_inten[PORTS];
static uint32_t g_status[PORTS];
static bool g_all_ones[PORTS];
static unsigned int g_writes[PORTS];
static xcpt_t g_handlers[256];
static void *g_arguments[256];
static bool g_attached[256];
static bool g_enabled[256];
static unsigned int g_attach_calls;
static unsigned int g_enable_calls;
static int g_fail_attach_irq = -1;
static int g_fail_enable_irq = -1;
static int g_fail_disable_irq = -1;
static bool g_interrupt;

static uintptr_t port_base(unsigned int port)
{
  return UINT32_C(0x1000) + (uintptr_t)port * 0x100u;
}

static int port_context(void *context)
{
  uintptr_t value = (uintptr_t)context;

  assert(value >= 1u && value <= PORTS);
  return (int)(value - 1u);
}

static int mock_read(void *context, uintptr_t base, uint32_t offset,
                     uint32_t *value)
{
  int port = port_context(context);

  assert(base == port_base((unsigned int)port) && value != NULL);
  if (g_all_ones[port])
    {
      *value = UINT32_MAX;
      return 0;
    }
  if (offset == INTEN)
    {
      *value = g_inten[port];
      return 0;
    }
  assert(offset == INTSTAT);
  *value = g_status[port];
  return 0;
}

static int mock_write(void *context, uintptr_t base, uint32_t offset,
                      uint32_t value)
{
  int port = port_context(context);

  assert(base == port_base((unsigned int)port));
  g_writes[port]++;
  if (offset == INTEN)
    {
      g_inten[port] = value;
    }
  else
    {
      assert(offset == INTSTAT);
      g_status[port] &= ~value;
    }
  return 0;
}

static void mock_barrier(void *context)
{
  (void)port_context(context);
}

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static int gic_attach(void *context, unsigned int irq, xcpt_t handler,
                      void *argument)
{
  (void)context;
  assert(irq < 256u && !g_attached[irq]);
  g_attach_calls++;
  if (g_fail_attach_irq == (int)irq)
    {
      g_fail_attach_irq = -1;
      return -EIO;
    }
  g_attached[irq] = true;
  g_handlers[irq] = handler;
  g_arguments[irq] = argument;
  return 0;
}

static int gic_detach(void *context, unsigned int irq, xcpt_t handler,
                      void *argument)
{
  (void)context;
  assert(irq < 256u);
  if (!g_attached[irq] || g_handlers[irq] != handler ||
      g_arguments[irq] != argument)
    {
      return -ENOENT;
    }
  g_attached[irq] = false;
  g_handlers[irq] = NULL;
  g_arguments[irq] = NULL;
  return 0;
}

static int gic_enable(void *context, unsigned int irq)
{
  (void)context;
  assert(irq < 256u && g_attached[irq]);
  g_enable_calls++;
  if (g_fail_enable_irq == (int)irq)
    {
      g_fail_enable_irq = -1;
      return -EIO;
    }
  g_enabled[irq] = true;
  return 0;
}

static int gic_disable(void *context, unsigned int irq)
{
  (void)context;
  assert(irq < 256u);
  if (g_fail_disable_irq == (int)irq)
    {
      g_fail_disable_irq = -1;
      return -EIO;
    }
  g_enabled[irq] = false;
  return 0;
}

static const struct bcm2711_pixelvalve_irq_gic_ops_s g_gic =
{
  gic_attach, gic_detach, gic_enable, gic_disable
};

static void reset_model(void)
{
  memset(g_inten, 0, sizeof(g_inten));
  memset(g_status, 0, sizeof(g_status));
  memset(g_all_ones, 0, sizeof(g_all_ones));
  memset(g_writes, 0, sizeof(g_writes));
  memset(g_handlers, 0, sizeof(g_handlers));
  memset(g_arguments, 0, sizeof(g_arguments));
  memset(g_attached, 0, sizeof(g_attached));
  memset(g_enabled, 0, sizeof(g_enabled));
  g_attach_calls = 0u;
  g_enable_calls = 0u;
  g_fail_attach_irq = -1;
  g_fail_enable_irq = -1;
  g_fail_disable_irq = -1;
  g_interrupt = false;
}

struct fixture_s
{
  struct bcm2711_pixelvalve_s pv[PORTS];
  struct bcm2711_pixelvalve_events_s events[PORTS];
  struct bcm2711_pixelvalve_irq_s router;
  bool armed[PORTS];
};

static void arm_port(struct fixture_s *fixture, unsigned int port)
{
  struct bcm2711_pixelvalve_s *pv = &fixture->pv[port];
  struct bcm2711_pixelvalve_events_s *events = &fixture->events[port];

  memset(pv, 0, sizeof(*pv));
  pv->identity = pv;
  pv->ready = true;
  pv->active = true;
  pv->base = port_base(port);
  pv->ops.read32 = mock_read;
  pv->ops.write32 = mock_write;
  pv->ops.barrier = mock_barrier;
  pv->ops.context = (void *)(uintptr_t)(port + 1u);
  memset(events, 0, sizeof(*events));
  assert(bcm2711_pixelvalve_events_initialize(
           events, pv, BCM2711_PIXELVALVE_EVENT_VFP_START) == 0);
  assert(bcm2711_pixelvalve_events_arm(events) == 0);
  fixture->armed[port] = true;
}

static void fixture_initialize(struct fixture_s *fixture)
{
  unsigned int port;

  memset(fixture, 0, sizeof(*fixture));
  assert(bcm2711_pixelvalve_irq_initialize(&fixture->router, &g_gic,
                                           (void *)0x4567) == 0);
  for (port = 0; port < PORTS; port++)
    {
      arm_port(fixture, port);
    }
}

static int fire(unsigned int irq, struct fixture_s *fixture)
{
  (void)fixture;
  assert(g_attached[irq] && g_handlers[irq] != NULL);
  return g_handlers[irq]((int)irq, NULL, g_arguments[irq]);
}

static void disarm_and_drain(struct fixture_s *fixture, unsigned int port)
{
  (void)bcm2711_pixelvalve_events_take(
    &fixture->events[port], BCM2711_PIXELVALVE_EVENT_ALL);
  assert(fixture->events[port].pending == 0u);
  assert(bcm2711_pixelvalve_events_disarm(&fixture->events[port]) == 0);
  fixture->armed[port] = false;
}

static void test_shared_pv1_pv4(void)
{
  struct fixture_s fixture;

  reset_model();
  fixture_initialize(&fixture);
  assert(bcm2711_pixelvalve_irq_attach(&fixture.router, 1u,
                                       &fixture.events[1]) == 0);
  assert(bcm2711_pixelvalve_irq_attach(&fixture.router, 1u,
                                       &fixture.events[1]) == -EBUSY);
  assert(g_attached[142] && g_attach_calls == 1u);
  assert(bcm2711_pixelvalve_irq_enable(&fixture.router) == -EBUSY);
  assert(!g_enabled[142]);
  assert(bcm2711_pixelvalve_irq_cover_quiet(&fixture.router, 4u) == 0);
  assert(bcm2711_pixelvalve_irq_attach(&fixture.router, 4u,
                                       &fixture.events[4]) == 0);
  assert(g_attach_calls == 1u);
  assert(bcm2711_pixelvalve_irq_enable(&fixture.router) == 0 &&
         g_enabled[142]);
  g_status[1] = BCM2711_PIXELVALVE_EVENT_VFP_START;
  g_status[4] = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(fire(142u, &fixture) == 0);
  assert(bcm2711_pixelvalve_irq_take(&fixture.router, 1u, 0xffu) ==
         BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(bcm2711_pixelvalve_irq_take(&fixture.router, 4u, 0xffu) ==
         BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(fixture.router.dispatches == 1u && fixture.router.handled == 2u);

  disarm_and_drain(&fixture, 1u);
  assert(bcm2711_pixelvalve_irq_detach(&fixture.router, 1u) == 0);
  assert(g_attached[142] && g_enabled[142]);
  g_status[4] = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(fire(142u, &fixture) == 0);
  assert(fixture.router.handled == 3u);
  disarm_and_drain(&fixture, 4u);
  assert(bcm2711_pixelvalve_irq_detach(&fixture.router, 4u) == 0);
  assert(!g_attached[142] && !g_enabled[142]);
  assert(bcm2711_pixelvalve_irq_close(&fixture.router) == 0 &&
         fixture.router.identity == NULL);
}

static void test_dedicated_lines_and_spurious(void)
{
  static const unsigned int ports[] = { 0u, 2u, 3u };
  static const unsigned int irqs[] = { 141u, 133u, 138u };
  struct fixture_s fixture;
  unsigned int index;

  for (index = 0; index < 3u; index++)
    {
      reset_model();
      fixture_initialize(&fixture);
      assert(bcm2711_pixelvalve_irq_attach(
               &fixture.router, ports[index],
               &fixture.events[ports[index]]) == 0);
      assert(bcm2711_pixelvalve_irq_enable(&fixture.router) == 0 &&
             g_enabled[irqs[index]]);
      g_status[ports[index]] = BCM2711_PIXELVALVE_EVENT_VFP_START;
      assert(fire(irqs[index], &fixture) == 0);
      assert(bcm2711_pixelvalve_irq_take(
               &fixture.router, ports[index], 0xffu) ==
             BCM2711_PIXELVALVE_EVENT_VFP_START);
      disarm_and_drain(&fixture, ports[index]);
      assert(bcm2711_pixelvalve_irq_detach(&fixture.router,
                                           ports[index]) == 0);
    }

  reset_model();
  fixture_initialize(&fixture);
  assert(bcm2711_pixelvalve_irq_attach(&fixture.router, 0u,
                                       &fixture.events[0]) == 0);
  assert(bcm2711_pixelvalve_irq_enable(&fixture.router) == 0);
  assert(fire(141u, &fixture) == -ENOENT);
  assert(!g_enabled[141] && fixture.router.fault &&
         fixture.router.last_error == -ENOENT);
  assert(bcm2711_pixelvalve_irq_recover_close(&fixture.router) == 0);
  assert(!g_attached[141] && !g_enabled[141]);
}

static void test_failures_and_cleanup(void)
{
  struct fixture_s fixture;

  reset_model();
  fixture_initialize(&fixture);
  g_fail_attach_irq = 141;
  assert(bcm2711_pixelvalve_irq_attach(&fixture.router, 0u,
                                       &fixture.events[0]) == -EIO);
  assert(fixture.router.fault);
  assert(bcm2711_pixelvalve_irq_recover_close(&fixture.router) == 0);

  reset_model();
  fixture_initialize(&fixture);
  assert(bcm2711_pixelvalve_irq_attach(&fixture.router, 0u,
                                       &fixture.events[0]) == 0);
  g_fail_enable_irq = 141;
  assert(bcm2711_pixelvalve_irq_enable(&fixture.router) == -EIO);
  assert(fixture.router.fault && !g_enabled[141]);
  assert(bcm2711_pixelvalve_irq_recover_close(&fixture.router) == 0);

  reset_model();
  fixture_initialize(&fixture);
  assert(bcm2711_pixelvalve_irq_attach(&fixture.router, 0u,
                                       &fixture.events[0]) == 0);
  assert(bcm2711_pixelvalve_irq_enable(&fixture.router) == 0);
  g_all_ones[0] = true;
  assert(fire(141u, &fixture) == -EIO);
  assert(fixture.router.fault && !g_enabled[141]);
  g_all_ones[0] = false;
  assert(bcm2711_pixelvalve_irq_recover_close(&fixture.router) == 0);
  assert(!g_attached[141]);
  assert((g_inten[0] & BCM2711_PIXELVALVE_EVENT_VFP_START) == 0u);

  reset_model();
  fixture_initialize(&fixture);
  assert(bcm2711_pixelvalve_irq_attach(&fixture.router, 1u,
                                       &fixture.events[1]) == 0);
  g_interrupt = true;
  assert(bcm2711_pixelvalve_irq_enable(&fixture.router) == -EPERM);
  assert(bcm2711_pixelvalve_irq_recover_close(&fixture.router) == -EPERM);
  g_interrupt = false;
  assert(bcm2711_pixelvalve_irq_recover_close(&fixture.router) == 0);
}

int main(void)
{
  reset_model();
  test_shared_pv1_pv4();
  test_dedicated_lines_and_spurious();
  test_failures_and_cleanup();
  puts("BCM2711 PixelValve shared IRQ router tests passed.");
  return 0;
}
