/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_hpd.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_hpd.h"

static bool hpd_valid(const struct raspi4b_hdmi_hpd_s *hpd)
{
  return hpd != NULL && hpd->identity == hpd && hpd->ready &&
         hpd->hdmi != NULL && hpd->l2 != NULL &&
         hpd->hpd.identity == &hpd->hpd && hpd->hpd.ready;
}

static int hpd_read(void *context, uint32_t *hotplug, bool *connected)
{
  struct raspi4b_hdmi_hpd_s *owner = context;
  struct bcm2711_hdmi_status_s status;
  int ret;

  ret = raspi4b_hdmi_observe(owner->hdmi, &status);
  if (ret < 0)
    {
      return ret;
    }
  *hotplug = status.hotplug;
  *connected = status.connected;
  return 0;
}

static int l2_dispatch(void *context, uint32_t pending)
{
  struct raspi4b_hdmi_hpd_s *owner = context;
  uint32_t events = 0u;

  if ((pending & UINT32_C(0x200)) != 0u)
    {
      events |= BCM2711_HDMI_HPD_EVENT_CONNECTED;
    }
  if ((pending & UINT32_C(0x400)) != 0u)
    {
      events |= BCM2711_HDMI_HPD_EVENT_REMOVED;
    }
  return events == 0u ? -EINVAL : bcm2711_hdmi_hpd_irq(&owner->hpd, events);
}

int raspi4b_hdmi_hpd_initialize(struct raspi4b_hdmi_hpd_s *hpd,
                                struct raspi4b_hdmi_s *hdmi,
                                struct raspi4b_hdmi_l2_s *l2)
{
  struct bcm2711_hdmi_hpd_ops_s ops = { hpd_read, NULL };
  int ret;

  if (hpd == NULL || hdmi == NULL || l2 == NULL || hpd->identity != NULL)
    {
      return -EINVAL;
    }
  memset(hpd, 0, sizeof(*hpd));
  hpd->hdmi = hdmi;
  hpd->l2 = l2;
  ops.context = hpd;
  ret = bcm2711_hdmi_hpd_initialize(&hpd->hpd, &ops);
  if (ret < 0)
    {
      memset(hpd, 0, sizeof(*hpd));
      return ret;
    }
  hpd->identity = hpd;
  hpd->ready = true;
  return 0;
}

int raspi4b_hdmi_hpd_start(struct raspi4b_hdmi_hpd_s *hpd)
{
  int ret;

  if (!hpd_valid(hpd))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (hpd->fault || hpd->started)
    {
      return hpd->fault ? -EUCLEAN : -EBUSY;
    }
  ret = raspi4b_hdmi_l2_set_dispatch(hpd->l2, l2_dispatch, hpd);
  if (ret < 0)
    {
      hpd->fault = hpd->started;
      hpd->last_error = ret;
      return ret;
    }
  ret = bcm2711_hdmi_l2_unmask_bits(&hpd->l2->session,
                                    RASPI4B_HDMI_HPD_BITS);
  if (ret < 0)
    {
      hpd->fault = true;
      hpd->last_error = ret;
      return ret;
    }
  hpd->started = true;
  hpd->last_error = 0;
  return 0;
}

int raspi4b_hdmi_hpd_irq(struct raspi4b_hdmi_hpd_s *hpd, uint32_t events)
{
  int ret;

  if (!hpd_valid(hpd))
    {
      return -ENODEV;
    }
  ret = bcm2711_hdmi_hpd_irq(&hpd->hpd, events);
  if (ret < 0)
    {
      hpd->fault = true;
      hpd->last_error = ret;
    }
  return ret;
}

int raspi4b_hdmi_hpd_service(struct raspi4b_hdmi_hpd_s *hpd,
                             bool *connected, uint32_t *hotplug)
{
  int ret;

  if (!hpd_valid(hpd) || connected == NULL || hotplug == NULL)
    {
      return !hpd_valid(hpd) ? -ENODEV : -EINVAL;
    }
  if (!hpd->started)
    {
      return -EBUSY;
    }
  ret = bcm2711_hdmi_hpd_service(&hpd->hpd, connected, hotplug);
  if (ret < 0)
    {
      hpd->fault = true;
      hpd->last_error = ret;
    }
  else
    {
      hpd->last_error = 0;
    }
  return ret;
}

int raspi4b_hdmi_hpd_stop(struct raspi4b_hdmi_hpd_s *hpd)
{
  int ret;

  if (!hpd_valid(hpd))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (hpd->fault)
    {
      return -EUCLEAN;
    }
  if (!hpd->started)
    {
      return -EINVAL;
    }
  ret = bcm2711_hdmi_l2_mask_bits(&hpd->l2->session,
                                  RASPI4B_HDMI_HPD_BITS);
  if (ret < 0)
    {
      hpd->fault = true;
      hpd->last_error = ret;
      return ret;
    }
  hpd->started = false;
  return 0;
}

int raspi4b_hdmi_hpd_recover_close(struct raspi4b_hdmi_hpd_s *hpd)
{
  int ret;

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
      return hpd->started ? -EBUSY : 0;
    }
  ret = bcm2711_hdmi_hpd_recover_close(&hpd->hpd);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2711_hdmi_l2_mask_bits(&hpd->l2->session,
                                  RASPI4B_HDMI_HPD_BITS);
  if (ret < 0)
    {
      hpd->last_error = ret;
      return ret;
    }
  hpd->started = false;
  hpd->fault = false;
  hpd->last_error = 0;
  return 0;
}

int raspi4b_hdmi_hpd_close(struct raspi4b_hdmi_hpd_s *hpd)
{
  if (!hpd_valid(hpd))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (hpd->fault || hpd->started || hpd->hpd.pending != 0u)
    {
      return hpd->fault ? -EUCLEAN : -EBUSY;
    }
  memset(hpd, 0, sizeof(*hpd));
  return 0;
}
