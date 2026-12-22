/****************************************************************************
 * drivers/gpu/bcm2711_pixelvalve_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_pixelvalve_irq.h"

#define BCM2711_PV_LINES 4u
#define PV_LINE_0 0u
#define PV_LINE_2 1u
#define PV_LINE_3 2u
#define PV_LINE_SHARED 3u

struct pv_route_s
{
  unsigned int irq;
  unsigned int line;
  uint8_t line_ports;
};

static const struct pv_route_s g_routes[BCM2711_PIXELVALVE_IRQ_PORTS] =
{
  { 141u, PV_LINE_0,      UINT8_C(0x01) },
  { 142u, PV_LINE_SHARED, UINT8_C(0x12) },
  { 133u, PV_LINE_2,      UINT8_C(0x04) },
  { 138u, PV_LINE_3,      UINT8_C(0x08) },
  { 142u, PV_LINE_SHARED, UINT8_C(0x12) }
};

static bool router_valid(const struct bcm2711_pixelvalve_irq_s *router)
{
  return router != NULL && router->identity == router && router->ready &&
         router->gic != NULL && router->gic->attach != NULL &&
         router->gic->detach != NULL && router->gic->enable != NULL &&
         router->gic->disable != NULL;
}

static unsigned int line_irq(unsigned int line)
{
  return line == PV_LINE_0 ? 141u : line == PV_LINE_2 ? 133u :
         line == PV_LINE_3 ? 138u : 142u;
}

static uint32_t line_ports(unsigned int line)
{
  uint32_t mask = 0u;
  unsigned int port;

  for (port = 0; port < BCM2711_PIXELVALVE_IRQ_PORTS; port++)
    {
      if (g_routes[port].line == line)
        {
          mask |= UINT32_C(1) << port;
        }
    }
  return mask;
}

static int router_fault(struct bcm2711_pixelvalve_irq_s *router, int error)
{
  router->fault = true;
  router->last_error = error;
  router->errors++;
  return error;
}

static int mask_line(struct bcm2711_pixelvalve_irq_s *router,
                     unsigned int line)
{
  int ret;

  if ((router->enabled_lines & (UINT32_C(1) << line)) == 0u)
    {
      return 0;
    }
  ret = router->gic->disable(router->gic_context, line_irq(line));
  if (ret == 0)
    {
      router->enabled_lines &= ~(UINT32_C(1) << line);
    }
  return ret;
}

static int mask_all(struct bcm2711_pixelvalve_irq_s *router)
{
  unsigned int line;
  int first_error = 0;

  for (line = 0; line < BCM2711_PV_LINES; line++)
    {
      int ret = mask_line(router, line);
      if (ret < 0 && first_error == 0)
        {
          first_error = ret;
        }
    }
  return first_error;
}

static int line_isr(int irq, void *context, void *argument)
{
  struct bcm2711_pixelvalve_irq_s *router = argument;
  unsigned int line = BCM2711_PV_LINES;
  unsigned int port;
  bool handled = false;

  (void)context;
  if (!router_valid(router) || router->fault)
    {
      return -EINVAL;
    }
  for (port = 0; port < BCM2711_PIXELVALVE_IRQ_PORTS; port++)
    {
      if (g_routes[port].irq == (unsigned int)irq)
        {
          line = g_routes[port].line;
          break;
        }
    }
  if (line == BCM2711_PV_LINES ||
      (router->enabled_lines & (UINT32_C(1) << line)) == 0u)
    {
      return -EINVAL;
    }
  router->dispatches++;
  for (port = 0; port < BCM2711_PIXELVALVE_IRQ_PORTS; port++)
    {
      uint32_t serviced;
      int ret;

      if (g_routes[port].line != line ||
          (router->active_ports & (UINT32_C(1) << port)) == 0u)
        {
          continue;
        }
      ret = bcm2711_pixelvalve_events_service(router->events[port],
                                               &serviced);
      if (ret < 0)
        {
          (void)router->gic->disable(router->gic_context, irq);
          router->enabled_lines &= ~(UINT32_C(1) << line);
          return router_fault(router, ret);
        }
      if (serviced != 0u)
        {
          handled = true;
          router->handled++;
        }
    }
  if (!handled)
    {
      (void)router->gic->disable(router->gic_context, irq);
      router->enabled_lines &= ~(UINT32_C(1) << line);
      return router_fault(router, -ENOENT);
    }
  return 0;
}

int bcm2711_pixelvalve_irq_initialize(
  struct bcm2711_pixelvalve_irq_s *router,
  const struct bcm2711_pixelvalve_irq_gic_ops_s *gic, void *gic_context)
{
  struct bcm2711_pixelvalve_irq_s local;

  if (router == NULL || gic == NULL || gic->attach == NULL ||
      gic->detach == NULL || gic->enable == NULL || gic->disable == NULL)
    {
      return -EINVAL;
    }
  if (router->identity != NULL)
    {
      return -EBUSY;
    }
  memset(&local, 0, sizeof(local));
  local.gic = gic;
  local.gic_context = gic_context;
  local.identity = router;
  local.ready = true;
  *router = local;
  return 0;
}

int bcm2711_pixelvalve_irq_attach(
  struct bcm2711_pixelvalve_irq_s *router, unsigned int port,
  struct bcm2711_pixelvalve_events_s *events)
{
  unsigned int line;
  uint32_t bit;
  bool was_enabled;
  int ret;

  if (!router_valid(router))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (router->fault)
    {
      return -EUCLEAN;
    }
  if (port >= BCM2711_PIXELVALVE_IRQ_PORTS || events == NULL ||
      events->identity != events || !events->ready || !events->armed ||
      events->fault)
    {
      return -EINVAL;
    }
  bit = UINT32_C(1) << port;
  if ((router->active_ports & bit) != 0u)
    {
      return -EBUSY;
    }
  line = g_routes[port].line;
  was_enabled = (router->enabled_lines & (UINT32_C(1) << line)) != 0u;
  if (was_enabled)
    {
      ret = mask_line(router, line);
      if (ret < 0)
        {
          return router_fault(router, ret);
        }
    }
  if ((router->attached_lines & (UINT32_C(1) << line)) == 0u)
    {
      ret = router->gic->attach(router->gic_context, line_irq(line),
                                line_isr, router);
      if (ret < 0)
        {
          return router_fault(router, ret);
        }
      router->attached_lines |= UINT32_C(1) << line;
    }
  router->events[port] = events;
  router->active_ports |= bit;
  router->quiet_ports &= ~bit;
  if (was_enabled)
    {
      ret = router->gic->enable(router->gic_context, line_irq(line));
      if (ret < 0)
        {
          return router_fault(router, ret);
        }
      router->enabled_lines |= UINT32_C(1) << line;
    }
  return 0;
}

int bcm2711_pixelvalve_irq_cover_quiet(
  struct bcm2711_pixelvalve_irq_s *router, unsigned int port)
{
  uint32_t bit;

  if (!router_valid(router))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (router->fault || port >= BCM2711_PIXELVALVE_IRQ_PORTS)
    {
      return router->fault ? -EUCLEAN : -EINVAL;
    }
  bit = UINT32_C(1) << port;
  if ((router->active_ports & bit) != 0u)
    {
      return -EBUSY;
    }
  router->quiet_ports |= bit;
  return 0;
}

int bcm2711_pixelvalve_irq_enable(struct bcm2711_pixelvalve_irq_s *router)
{
  unsigned int line;
  uint32_t enabled = 0u;

  if (!router_valid(router))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (router->fault)
    {
      return -EUCLEAN;
    }
  if (router->active_ports == 0u)
    {
      return -EINVAL;
    }
  if (router->enabled_lines != 0u)
    {
      return -EBUSY;
    }
  for (line = 0; line < BCM2711_PV_LINES; line++)
    {
      uint32_t ports = line_ports(line);

      if ((router->active_ports & ports) == 0u)
        {
          continue;
        }
      if (((router->active_ports | router->quiet_ports) & ports) != ports)
        {
          return -EBUSY;
        }
    }
  for (line = 0; line < BCM2711_PV_LINES; line++)
    {
      int ret;

      if ((router->active_ports & line_ports(line)) == 0u)
        {
          continue;
        }
      ret = router->gic->enable(router->gic_context, line_irq(line));
      if (ret < 0)
        {
          unsigned int previous = 0u;

          for (previous = 0u; previous < line; previous++)
            {
              if ((enabled & (UINT32_C(1) << previous)) != 0u)
                {
                  (void)router->gic->disable(router->gic_context,
                                             line_irq(previous));
                }
            }
          return router_fault(router, ret);
        }
      enabled |= UINT32_C(1) << line;
    }
  router->enabled_lines = enabled;
  return 0;
}

int bcm2711_pixelvalve_irq_disable(struct bcm2711_pixelvalve_irq_s *router)
{
  int ret;

  if (!router_valid(router))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  ret = mask_all(router);
  return ret < 0 ? router_fault(router, ret) : 0;
}

int bcm2711_pixelvalve_irq_detach(
  struct bcm2711_pixelvalve_irq_s *router, unsigned int port)
{
  struct bcm2711_pixelvalve_events_s *events;
  uint32_t bit;
  unsigned int line;
  bool was_enabled;
  bool last;
  int ret;

  if (!router_valid(router))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (router->fault)
    {
      return -EUCLEAN;
    }
  if (port >= BCM2711_PIXELVALVE_IRQ_PORTS)
    {
      return -EINVAL;
    }
  bit = UINT32_C(1) << port;
  if ((router->active_ports & bit) == 0u)
    {
      return -ENODEV;
    }
  events = router->events[port];
  if (events == NULL || events->armed || events->pending != 0u ||
      events->fault)
    {
      return -EBUSY;
    }
  line = g_routes[port].line;
  was_enabled = (router->enabled_lines & (UINT32_C(1) << line)) != 0u;
  if (was_enabled)
    {
      ret = mask_line(router, line);
      if (ret < 0)
        {
          return router_fault(router, ret);
        }
    }
  last = (router->active_ports & line_ports(line)) == bit;
  if (last)
    {
      ret = router->gic->detach(router->gic_context, line_irq(line),
                                line_isr, router);
      if (ret < 0)
        {
          return router_fault(router, ret);
        }
      router->attached_lines &= ~(UINT32_C(1) << line);
    }
  router->events[port] = NULL;
  router->active_ports &= ~bit;
  router->quiet_ports |= bit;
  if (was_enabled && !last)
    {
      ret = router->gic->enable(router->gic_context, line_irq(line));
      if (ret < 0)
        {
          return router_fault(router, ret);
        }
      router->enabled_lines |= UINT32_C(1) << line;
    }
  return 0;
}

int bcm2711_pixelvalve_irq_close(struct bcm2711_pixelvalve_irq_s *router)
{
  if (!router_valid(router))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (router->fault)
    {
      return -EUCLEAN;
    }
  if (router->active_ports != 0u || router->attached_lines != 0u ||
      router->enabled_lines != 0u)
    {
      return -EBUSY;
    }
  memset(router, 0, sizeof(*router));
  return 0;
}

int bcm2711_pixelvalve_irq_recover_close(
  struct bcm2711_pixelvalve_irq_s *router)
{
  unsigned int port;
  int ret;

  if (!router_valid(router))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (router->fault)
    {
      ret = mask_all(router);
      if (ret < 0)
        {
          return router_fault(router, ret);
        }
    }
  for (port = 0; port < BCM2711_PIXELVALVE_IRQ_PORTS; port++)
    {
      if ((router->active_ports & (UINT32_C(1) << port)) == 0u)
        {
          continue;
        }
      ret = bcm2711_pixelvalve_events_recover_close(router->events[port]);
      if (ret < 0)
        {
          return router_fault(router, ret);
        }
      router->events[port] = NULL;
      router->active_ports &= ~(UINT32_C(1) << port);
    }
  for (port = 0; port < BCM2711_PV_LINES; port++)
    {
      if ((router->attached_lines & (UINT32_C(1) << port)) == 0u)
        {
          continue;
        }
      ret = router->gic->detach(router->gic_context, line_irq(port),
                                line_isr, router);
      if (ret < 0)
        {
          return router_fault(router, ret);
        }
      router->attached_lines &= ~(UINT32_C(1) << port);
    }
  router->enabled_lines = 0u;
  router->quiet_ports = 0u;
  router->fault = false;
  router->last_error = 0;
  return 0;
}

uint32_t bcm2711_pixelvalve_irq_take(
  struct bcm2711_pixelvalve_irq_s *router, unsigned int port, uint32_t mask)
{
  if (!router_valid(router) || port >= BCM2711_PIXELVALVE_IRQ_PORTS ||
      router->events[port] == NULL)
    {
      return 0u;
    }
  return bcm2711_pixelvalve_events_take(router->events[port], mask);
}
