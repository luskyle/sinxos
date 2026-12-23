/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_hpd.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi_hpd.h"

static bool hpd_valid(const struct bcm2711_hdmi_hpd_s *hpd)
{
  return hpd != NULL && hpd->identity == hpd && hpd->ready &&
         hpd->ops.observe != NULL;
}

static void hpd_fault(struct bcm2711_hdmi_hpd_s *hpd, int error)
{
  hpd->fault = true;
  hpd->last_error = error;
}

int bcm2711_hdmi_hpd_initialize(struct bcm2711_hdmi_hpd_s *hpd,
                                const struct bcm2711_hdmi_hpd_ops_s *ops)
{
  if (hpd == NULL || ops == NULL || ops->observe == NULL ||
      hpd->identity != NULL)
    {
      return -EINVAL;
    }
  memset(hpd, 0, sizeof(*hpd));
  hpd->ops = *ops;
  hpd->identity = hpd;
  hpd->ready = true;
  return 0;
}

int bcm2711_hdmi_hpd_irq(struct bcm2711_hdmi_hpd_s *hpd, uint32_t events)
{
  if (!hpd_valid(hpd))
    {
      return -ENODEV;
    }
  if (hpd->fault)
    {
      return -EUCLEAN;
    }
  if (events == 0u || (events & ~BCM2711_HDMI_HPD_EVENT_ALL) != 0u)
    {
      return -EINVAL;
    }
  hpd->pending |= events;
  hpd->observed |= events;
  hpd->services++;
  return 0;
}

int bcm2711_hdmi_hpd_peek(const struct bcm2711_hdmi_hpd_s *hpd)
{
  return hpd_valid(hpd) ? (int)hpd->pending : -ENODEV;
}

int bcm2711_hdmi_hpd_observe(struct bcm2711_hdmi_hpd_s *hpd,
                             bool *connected, uint32_t *hotplug)
{
  uint32_t local_hotplug;
  bool local_connected;
  int ret;

  if (!hpd_valid(hpd) || connected == NULL || hotplug == NULL)
    {
      return !hpd_valid(hpd) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (hpd->fault)
    {
      return -EUCLEAN;
    }
  ret = hpd->ops.observe(hpd->ops.context, &local_hotplug, &local_connected);
  if (ret < 0)
    {
      hpd_fault(hpd, ret);
      return ret;
    }
  if (local_hotplug == UINT32_MAX)
    {
      hpd_fault(hpd, -EUCLEAN);
      return -EUCLEAN;
    }
  hpd->hotplug = local_hotplug;
  hpd->connected = local_connected;
  hpd->status_valid = true;
  hpd->last_error = 0;
  *connected = local_connected;
  *hotplug = local_hotplug;
  return 0;
}

static int hpd_service(struct bcm2711_hdmi_hpd_s *hpd, uint32_t events,
                       bool *connected, uint32_t *hotplug)
{
  uint32_t local_hotplug;
  bool local_connected;
  uint32_t consume;
  int ret;

  if (!hpd_valid(hpd) || connected == NULL || hotplug == NULL)
    {
      return !hpd_valid(hpd) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (hpd->fault)
    {
      return -EUCLEAN;
    }
  consume = (events == 0u ? hpd->pending : events) & hpd->pending;
  if (consume == 0u)
    {
      return -ENOENT;
    }
  ret = hpd->ops.observe(hpd->ops.context, &local_hotplug, &local_connected);
  if (ret < 0)
    {
      hpd_fault(hpd, ret);
      return ret;
    }
  if (local_hotplug == UINT32_MAX)
    {
      hpd_fault(hpd, -EUCLEAN);
      return -EUCLEAN;
    }
  hpd->pending &= ~consume;
  hpd->hotplug = local_hotplug;
  hpd->connected = local_connected;
  hpd->status_valid = true;
  hpd->last_error = 0;
  *connected = local_connected;
  *hotplug = local_hotplug;
  return 0;
}

int bcm2711_hdmi_hpd_service(struct bcm2711_hdmi_hpd_s *hpd,
                             bool *connected, uint32_t *hotplug)
{
  return hpd_service(hpd, hpd == NULL ? 0u : hpd->pending, connected,
                     hotplug);
}

int bcm2711_hdmi_hpd_service_line(struct bcm2711_hdmi_hpd_s *hpd,
                                  unsigned int line, bool *connected,
                                  uint32_t *hotplug)
{
  if (line >= 2u)
    {
      return -EINVAL;
    }
  return hpd_service(hpd, line == 0u ? BCM2711_HDMI_HPD_EVENT_CONNECTED :
                                    BCM2711_HDMI_HPD_EVENT_REMOVED,
                     connected, hotplug);
}

int bcm2711_hdmi_hpd_recover_close(struct bcm2711_hdmi_hpd_s *hpd)
{
  if (!hpd_valid(hpd))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!hpd->fault)
    {
      return hpd->pending != 0u ? -EBUSY : 0;
    }
  hpd->pending = 0u;
  hpd->observed = 0u;
  hpd->fault = false;
  hpd->last_error = 0;
  return 0;
}

int bcm2711_hdmi_hpd_uninitialize(struct bcm2711_hdmi_hpd_s *hpd)
{
  if (!hpd_valid(hpd))
    {
      return -ENODEV;
    }
  if (hpd->pending != 0u || hpd->fault)
    {
      return hpd->fault ? -EUCLEAN : -EBUSY;
    }
  memset(hpd, 0, sizeof(*hpd));
  return 0;
}
