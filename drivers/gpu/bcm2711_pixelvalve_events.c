/****************************************************************************
 * drivers/gpu/bcm2711_pixelvalve_events.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_pixelvalve_events.h"

#define PV_INTEN  0x24u
#define PV_INTSTAT 0x28u

static bool events_linked(const struct bcm2711_pixelvalve_events_s *events)
{
  return events != NULL && events->identity == events && events->ready &&
         events->pixelvalve != NULL &&
         events->pixelvalve->identity == events->pixelvalve &&
         events->pixelvalve->ready &&
         events->pixelvalve->ops.read32 != NULL &&
         events->pixelvalve->ops.write32 != NULL &&
         events->pixelvalve->ops.barrier != NULL &&
         events->owned_events != 0u &&
         (events->owned_events & ~BCM2711_PIXELVALVE_EVENT_ALL) == 0u;
}

static int events_read(struct bcm2711_pixelvalve_events_s *events,
                       uint32_t offset, uint32_t *value)
{
  struct bcm2711_pixelvalve_s *pv = events->pixelvalve;
  int ret;

  ret = pv->ops.read32(pv->ops.context, pv->base, offset, value);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0 && *value == UINT32_MAX)
    {
      ret = -EIO;
    }
  return ret;
}

static int events_write(struct bcm2711_pixelvalve_events_s *events,
                        uint32_t offset, uint32_t value)
{
  struct bcm2711_pixelvalve_s *pv = events->pixelvalve;
  int ret = pv->ops.write32(pv->ops.context, pv->base, offset, value);

  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      pv->ops.barrier(pv->ops.context);
    }
  return ret;
}

static int events_write_verify(struct bcm2711_pixelvalve_events_s *events,
                               uint32_t offset, uint32_t value)
{
  uint32_t actual;
  int ret = events_write(events, offset, value);

  if (ret == 0)
    {
      ret = events_read(events, offset, &actual);
    }
  return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;
}

static int events_fault(struct bcm2711_pixelvalve_events_s *events,
                        int error)
{
  events->fault = true;
  events->last_error = error;
  return error;
}

static int events_clear_owned(struct bcm2711_pixelvalve_events_s *events,
                              uint32_t observed)
{
  uint32_t status;
  int ret;

  if (observed == 0u)
    {
      return 0;
    }
  ret = events_write(events, PV_INTSTAT, observed);
  if (ret == 0)
    {
      ret = events_read(events, PV_INTSTAT, &status);
    }
  if (ret == 0 && (status & observed) != 0u)
    {
      ret = -EUCLEAN;
    }
  return ret;
}

int bcm2711_pixelvalve_events_initialize(
  struct bcm2711_pixelvalve_events_s *events,
  struct bcm2711_pixelvalve_s *pixelvalve, uint32_t owned_events)
{
  struct bcm2711_pixelvalve_events_s local;

  if (events == NULL || pixelvalve == NULL ||
      pixelvalve->identity != pixelvalve || !pixelvalve->ready ||
      pixelvalve->ops.read32 == NULL || pixelvalve->ops.write32 == NULL ||
      pixelvalve->ops.barrier == NULL || owned_events == 0u ||
      (owned_events & ~BCM2711_PIXELVALVE_EVENT_ALL) != 0u)
    {
      return -EINVAL;
    }
  if (events->identity != NULL)
    {
      return -EBUSY;
    }
  memset(&local, 0, sizeof(local));
  local.pixelvalve = pixelvalve;
  local.owned_events = owned_events;
  local.identity = events;
  local.ready = true;
  *events = local;
  return 0;
}

int bcm2711_pixelvalve_events_arm(
  struct bcm2711_pixelvalve_events_s *events)
{
  uint32_t inten;
  uint32_t status;
  int ret;

  if (!events_linked(events))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (events->fault || events->pixelvalve->fault)
    {
      return -EUCLEAN;
    }
  if (events->armed || !events->pixelvalve->active)
    {
      return -EBUSY;
    }
  ret = events_read(events, PV_INTEN, &inten);
  if (ret < 0)
    {
      return ret;
    }
  if ((inten & ~events->owned_events) != 0u)
    {
      return -EBUSY;
    }

  events->saved_inten = inten;
  events->armed = true;
  ret = events_write_verify(events, PV_INTEN, inten & ~events->owned_events);
  if (ret == 0)
    {
      ret = events_read(events, PV_INTSTAT, &status);
    }
  if (ret == 0)
    {
      ret = events_clear_owned(events, status & events->owned_events);
    }
  if (ret == 0)
    {
      ret = events_write_verify(events, PV_INTEN,
                                events->saved_inten | events->owned_events);
    }
  if (ret < 0)
    {
      return events_fault(events, ret);
    }
  events->last_error = 0;
  return 0;
}

int bcm2711_pixelvalve_events_service(
  struct bcm2711_pixelvalve_events_s *events, uint32_t *serviced)
{
  uint32_t status;
  uint32_t observed;
  int ret;

  if (serviced != NULL)
    {
      *serviced = 0u;
    }
  if (!events_linked(events))
    {
      return -ENODEV;
    }
  if (events->fault || events->pixelvalve->fault)
    {
      return -EUCLEAN;
    }
  if (!events->armed)
    {
      return -EINVAL;
    }
  ret = events_read(events, PV_INTSTAT, &status);
  if (ret < 0)
    {
      return events_fault(events, ret);
    }
  observed = status & events->owned_events;
  if (observed == 0u)
    {
      return 0;
    }
  ret = events_clear_owned(events, observed);
  if (ret < 0)
    {
      return events_fault(events, ret);
    }
  events->services++;
  events->pending |= observed;
  events->observed |= observed;
  if (serviced != NULL)
    {
      *serviced = observed;
    }
  return 0;
}

int bcm2711_pixelvalve_events_disarm(
  struct bcm2711_pixelvalve_events_s *events)
{
  uint32_t status;
  uint32_t inten;
  int ret;

  if (!events_linked(events))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (events->fault || events->pixelvalve->fault)
    {
      return -EUCLEAN;
    }
  if (!events->armed)
    {
      return -EINVAL;
    }
  ret = events_read(events, PV_INTSTAT, &status);
  if (ret == 0 && (status & events->owned_events) != 0u)
    {
      return events_fault(events, -EUCLEAN);
    }
  if (ret == 0)
    {
      ret = events_read(events, PV_INTEN, &inten);
    }
  if (ret == 0 && inten != (events->saved_inten | events->owned_events))
    {
      return events_fault(events, -EUCLEAN);
    }
  if (ret == 0)
    {
      ret = events_write_verify(events, PV_INTEN, events->saved_inten);
    }
  if (ret < 0)
    {
      return events_fault(events, ret);
    }
  events->armed = false;
  events->saved_inten = 0u;
  events->last_error = 0;
  return 0;
}

int bcm2711_pixelvalve_events_recover_close(
  struct bcm2711_pixelvalve_events_s *events)
{
  uint32_t inten;
  uint32_t status;
  int ret;

  if (!events_linked(events))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!events->fault && !events->pixelvalve->fault)
    {
      return events->armed ? bcm2711_pixelvalve_events_disarm(events) : 0;
    }
  ret = events_read(events, PV_INTEN, &inten);
  if (ret == 0)
    {
      ret = events_write_verify(events, PV_INTEN,
                                inten & ~events->owned_events);
    }
  if (ret == 0)
    {
      ret = events_read(events, PV_INTSTAT, &status);
    }
  if (ret == 0)
    {
      ret = events_clear_owned(events, status & events->owned_events);
    }
  if (ret < 0)
    {
      return events_fault(events, ret);
    }
  events->armed = false;
  events->fault = false;
  events->last_error = 0;
  return 0;
}

int bcm2711_pixelvalve_events_uninitialize(
  struct bcm2711_pixelvalve_events_s *events)
{
  if (!events_linked(events))
    {
      return -ENODEV;
    }
  if (events->fault || events->armed || events->pending != 0u)
    {
      return -EBUSY;
    }
  memset(events, 0, sizeof(*events));
  return 0;
}

uint32_t bcm2711_pixelvalve_events_take(
  struct bcm2711_pixelvalve_events_s *events, uint32_t mask)
{
  uint32_t value;

  if (!events_linked(events))
    {
      return 0u;
    }
  value = events->pending & mask;
  events->pending &= ~mask;
  return value;
}

uint32_t bcm2711_pixelvalve_events_peek(
  const struct bcm2711_pixelvalve_events_s *events, uint32_t mask)
{
  return events_linked(events) ? events->pending & mask : 0u;
}

uint64_t bcm2711_pixelvalve_events_service_count(
  const struct bcm2711_pixelvalve_events_s *events)
{
  return events_linked(events) ? events->services : 0u;
}
