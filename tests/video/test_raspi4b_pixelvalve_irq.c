/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_pixelvalve_irq.h"

static const struct bcm2711_pixelvalve_irq_gic_ops_s *g_ops;
static bool g_interrupt;
static unsigned int g_attach_calls;
static unsigned int g_detach_calls;
static unsigned int g_enable_calls;
static unsigned int g_disable_calls;
static unsigned int g_router_attach_port;
static unsigned int g_router_detach_port;
static int g_last_irq;

static int dummy_isr(int irq, void *context, void *argument)
{
  (void)irq;
  (void)context;
  (void)argument;
  return 0;
}

int irq_attach_exclusive(int irq, xcpt_t isr, void *argument)
{
  (void)argument;
  assert(irq >= 0 && isr != NULL);
  g_attach_calls++;
  g_last_irq = irq;
  return 0;
}

int irq_detach_exclusive(int irq, xcpt_t isr, void *argument)
{
  (void)argument;
  assert(irq >= 0 && isr != NULL);
  g_detach_calls++;
  g_last_irq = irq;
  return 0;
}

void up_enable_irq(int irq)
{
  assert(irq >= 0);
  g_enable_calls++;
  g_last_irq = irq;
}

void up_disable_irq(int irq)
{
  assert(irq >= 0);
  g_disable_calls++;
  g_last_irq = irq;
}

bool up_interrupt_context(void)
{
  return g_interrupt;
}

int bcm2711_pixelvalve_irq_initialize(
  struct bcm2711_pixelvalve_irq_s *router,
  const struct bcm2711_pixelvalve_irq_gic_ops_s *gic, void *context)
{
  (void)context;
  assert(router != NULL && gic != NULL);
  memset(router, 0, sizeof(*router));
  router->identity = router;
  router->ready = true;
  router->gic = gic;
  g_ops = gic;
  return 0;
}

int bcm2711_pixelvalve_irq_attach(
  struct bcm2711_pixelvalve_irq_s *router, unsigned int port,
  struct bcm2711_pixelvalve_events_s *events)
{
  assert(router != NULL && events != NULL);
  g_router_attach_port = port;
  router->active_ports |= UINT32_C(1) << port;
  return 0;
}

int bcm2711_pixelvalve_irq_cover_quiet(
  struct bcm2711_pixelvalve_irq_s *router, unsigned int port)
{
  assert(router != NULL);
  router->quiet_ports |= UINT32_C(1) << port;
  return 0;
}

int bcm2711_pixelvalve_irq_enable(struct bcm2711_pixelvalve_irq_s *router)
{
  assert(router != NULL);
  return 0;
}

int bcm2711_pixelvalve_irq_disable(struct bcm2711_pixelvalve_irq_s *router)
{
  assert(router != NULL);
  return 0;
}

int bcm2711_pixelvalve_irq_detach(
  struct bcm2711_pixelvalve_irq_s *router, unsigned int port)
{
  assert(router != NULL);
  g_router_detach_port = port;
  router->active_ports &= ~(UINT32_C(1) << port);
  return 0;
}

int bcm2711_pixelvalve_irq_close(struct bcm2711_pixelvalve_irq_s *router)
{
  assert(router != NULL);
  memset(router, 0, sizeof(*router));
  return 0;
}

int bcm2711_pixelvalve_irq_recover_close(
  struct bcm2711_pixelvalve_irq_s *router)
{
  assert(router != NULL);
  router->fault = false;
  return 0;
}

uint32_t bcm2711_pixelvalve_irq_take(
  struct bcm2711_pixelvalve_irq_s *router, unsigned int port, uint32_t mask)
{
  (void)router;
  (void)port;
  return mask & UINT32_C(0x80);
}

static void make_session(struct raspi4b_pixelvalve_s *session,
                         unsigned int port)
{
  memset(session, 0, sizeof(*session));
  session->identity = session;
  session->ready = true;
  session->port = (uint8_t)port;
  session->controller.identity = &session->controller;
  session->controller.ready = true;
}

int main(void)
{
  struct raspi4b_pixelvalve_irq_s owner;
  struct raspi4b_pixelvalve_s session;
  struct raspi4b_pixelvalve_s other;
  struct bcm2711_pixelvalve_events_s events;

  memset(&owner, 0, sizeof(owner));
  memset(&events, 0, sizeof(events));
  assert(raspi4b_pixelvalve_irq_initialize(NULL) == -EINVAL);
  assert(raspi4b_pixelvalve_irq_initialize(&owner) == 0);
  assert(owner.identity == &owner && owner.ready && g_ops != NULL);
  assert(raspi4b_pixelvalve_irq_initialize(&owner) == -EBUSY);

  assert(g_ops->attach(NULL, 141u, dummy_isr, NULL) == 0);
  assert(g_ops->attach(NULL, 142u, dummy_isr, NULL) == 0);
  assert(g_ops->attach(NULL, 133u, dummy_isr, NULL) == 0);
  assert(g_ops->attach(NULL, 138u, dummy_isr, NULL) == 0);
  assert(g_ops->attach(NULL, 139u, dummy_isr, NULL) == -EINVAL);
  assert(g_ops->attach(NULL, 141u, NULL, NULL) == -EINVAL);
  assert(g_attach_calls == 4u);
  assert(g_ops->detach(NULL, 142u, dummy_isr, NULL) == 0);
  assert(g_ops->detach(NULL, 140u, dummy_isr, NULL) == -EINVAL);
  assert(g_detach_calls == 1u);
  assert(g_ops->enable(NULL, 141u) == 0 && g_enable_calls == 1u);
  assert(g_ops->enable(NULL, 140u) == -EINVAL);
  assert(g_ops->disable(NULL, 142u) == 0 && g_disable_calls == 1u);
  assert(g_ops->disable(NULL, 1u) == -EINVAL);

  make_session(&session, 0u);
  events.pixelvalve = &session.controller;
  assert(raspi4b_pixelvalve_irq_attach(&owner, &session, &events) == 0 &&
         g_router_attach_port == 0u);
  make_session(&session, 1u);
  events.pixelvalve = &session.controller;
  assert(raspi4b_pixelvalve_irq_attach(&owner, &session, &events) == 0 &&
         g_router_attach_port == 1u);
  session.port = 5u;
  assert(raspi4b_pixelvalve_irq_attach(&owner, &session, &events) ==
         -EINVAL);
  make_session(&session, 0u);
  events.pixelvalve = NULL;
  assert(raspi4b_pixelvalve_irq_attach(&owner, &session, &events) ==
         -EINVAL);
  make_session(&other, 0u);
  events.pixelvalve = &other.controller;
  assert(raspi4b_pixelvalve_irq_attach(&owner, &session, &events) ==
         -EINVAL);
  events.pixelvalve = &session.controller;
  assert(raspi4b_pixelvalve_irq_cover_quiet(&owner, 4u) == 0 &&
         (owner.router.quiet_ports & UINT32_C(0x10)) != 0u);
  assert(raspi4b_pixelvalve_irq_enable(&owner) == 0);
  assert(raspi4b_pixelvalve_irq_disable(&owner) == 0);
  assert(raspi4b_pixelvalve_irq_take(&owner, 0u, 0xffu) == 0x80u);
  assert(raspi4b_pixelvalve_irq_detach(&owner, &session) == 0 &&
         g_router_detach_port == 0u);
  assert(raspi4b_pixelvalve_irq_recover_close(&owner) == 0);
  assert(raspi4b_pixelvalve_irq_close(&owner) == 0 &&
         owner.identity == NULL);

  puts("Pi 4B PixelValve native IRQ binding tests passed.");
  return 0;
}
