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
  uint32_t connected;
  uint32_t removed;

  if (owner->l2->port == 0u)
    {
      connected = UINT32_C(0x10);
      removed = UINT32_C(0x20);
    }
  else
    {
      connected = UINT32_C(0x400);
      removed = UINT32_C(0x800);
    }
  if ((pending & connected) != 0u)
    {
      events |= BCM2711_HDMI_HPD_EVENT_CONNECTED;
    }
  if ((pending & removed) != 0u)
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
  if (hpd->fault || hpd->started || hpd->parent_held)
    {
      return hpd->fault ? -EUCLEAN : -EBUSY;
    }
  ret = raspi4b_hdmi_l2_controller_parent_acquire(hpd->l2->controller);
  if (ret < 0)
    {
      hpd->fault = hpd->l2->controller->controller.fault;
      hpd->last_error = ret;
      return ret;
    }
  hpd->parent_held = true;
  ret = raspi4b_hdmi_l2_controller_parent_disarm(hpd->l2->controller);
  if (ret == 0)
    {
      ret = raspi4b_hdmi_l2_client_start(
        hpd->l2, RASPI4B_HDMI_L2_CLIENT_HPD, l2_dispatch, hpd);
    }
  if (ret < 0)
    {
      int release = raspi4b_hdmi_l2_controller_parent_release(
        hpd->l2->controller);

      if (release == 0)
        {
          hpd->parent_held = false;
        }
      hpd->fault = true;
      hpd->last_error = ret;
      return ret;
    }
  hpd->started = true;
  ret = raspi4b_hdmi_l2_controller_parent_arm(hpd->l2->controller);
  if (ret < 0)
    {
      hpd->fault = true;
      hpd->last_error = ret;
      return ret;
    }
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

int raspi4b_hdmi_hpd_observe(struct raspi4b_hdmi_hpd_s *hpd,
                             bool *connected, uint32_t *hotplug)
{
  int ret;

  if (!hpd_valid(hpd) || connected == NULL || hotplug == NULL)
    {
      return !hpd_valid(hpd) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!hpd->started)
    {
      return -EBUSY;
    }
  ret = bcm2711_hdmi_hpd_observe(&hpd->hpd, connected, hotplug);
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
  if (!hpd->started || !hpd->parent_held)
    {
      return -EINVAL;
    }
  ret = raspi4b_hdmi_l2_controller_parent_disarm(hpd->l2->controller);
  if (ret < 0)
    {
      hpd->fault = true;
      hpd->last_error = ret;
      return ret;
    }
  ret = raspi4b_hdmi_l2_client_stop(hpd->l2,
                                    RASPI4B_HDMI_L2_CLIENT_HPD);
  if (ret < 0)
    {
      int arm = raspi4b_hdmi_l2_controller_parent_arm(hpd->l2->controller);

      hpd->fault = true;
      hpd->last_error = ret;
      return arm < 0 ? arm : ret;
    }
  hpd->started = false;
  ret = raspi4b_hdmi_l2_controller_parent_release(hpd->l2->controller);
  if (ret < 0)
    {
      hpd->fault = true;
      hpd->last_error = ret;
      return ret;
    }
  hpd->parent_held = false;
  hpd->last_error = 0;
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
      return hpd->started || hpd->parent_held ? -EBUSY : 0;
    }
  if (hpd->l2->controller != NULL &&
      hpd->l2->controller->controller.fault)
    {
      ret = raspi4b_hdmi_l2_controller_parent_recover_close(
        hpd->l2->controller);
      if (ret < 0)
        {
          hpd->last_error = ret;
          return ret;
        }
      hpd->started = false;
      hpd->parent_held = false;
      hpd->fault = false;
      hpd->last_error = 0;
      return 0;
    }
  ret = bcm2711_hdmi_hpd_recover_close(&hpd->hpd);
  if (ret < 0)
    {
      return ret;
    }
  if (hpd->parent_held)
    {
      ret = raspi4b_hdmi_l2_controller_parent_disarm(hpd->l2->controller);
      if (ret < 0)
        {
          hpd->last_error = ret;
          return ret;
        }
      if (hpd->started)
        {
          ret = raspi4b_hdmi_l2_client_stop(hpd->l2,
                                            RASPI4B_HDMI_L2_CLIENT_HPD);
          if (ret < 0)
            {
              hpd->last_error = ret;
              return ret;
            }
          hpd->started = false;
        }
      ret = raspi4b_hdmi_l2_controller_parent_release(hpd->l2->controller);
      if (ret < 0)
        {
          hpd->last_error = ret;
          return ret;
        }
      hpd->parent_held = false;
    }
  else if (hpd->started)
    {
      ret = raspi4b_hdmi_l2_client_stop(hpd->l2,
                                        RASPI4B_HDMI_L2_CLIENT_HPD);
      if (ret < 0)
        {
          hpd->last_error = ret;
          return ret;
        }
      hpd->started = false;
    }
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
  if (hpd->fault || hpd->started || hpd->parent_held ||
      hpd->hpd.pending != 0u)
    {
      return hpd->fault ? -EUCLEAN : -EBUSY;
    }
  memset(hpd, 0, sizeof(*hpd));
  return 0;
}
