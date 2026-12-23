/****************************************************************************
 * drivers/gpu/bcm2711_hdmi.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi.h"

#define HDMI_CORE_REV 0x000u
#define HDMI_HOTPLUG  0x1a8u
#define HDMI_HOTPLUG_CONNECTED UINT32_C(1)
#define HDMI_DVP_CTL 0x000u
#define HDMI_CLOCK_STOP 0x0bcu
#define HDMI_CLOCK_STOP_PIXEL (UINT32_C(1) << 1)
#define HDMI0_MAX_CLOCK_HZ UINT32_C(600000000)
#define HDMI1_MAX_CLOCK_HZ UINT32_C(340000000)
#define HDMI_HSM_MIN_HZ UINT32_C(120000000)

static bool hdmi_linked(const struct bcm2711_hdmi_s *hdmi)
{
  return hdmi != NULL && hdmi->identity == hdmi && hdmi->ready &&
         hdmi->port < 2u && hdmi->ops.read32 != NULL;
}

static int hdmi_read(struct bcm2711_hdmi_s *hdmi, unsigned int window,
                     uint32_t offset, uint32_t *value)
{
  uint32_t observed = UINT32_MAX;
  int ret;

  ret = hdmi->ops.read32(hdmi->ops.context, window,
                         hdmi->base[window], offset, &observed);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0 && observed == UINT32_MAX)
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      *value = observed;
    }
  return ret;
}

static int hdmi_write_verify(struct bcm2711_hdmi_s *hdmi,
                             unsigned int window, uint32_t offset,
                             uint32_t value)
{
  uint32_t actual;
  int ret;

  if (hdmi->ops.write32 == NULL || hdmi->ops.barrier == NULL)
    {
      return -ENOTSUP;
    }
  ret = hdmi->ops.write32(hdmi->ops.context, window,
                          hdmi->base[window], offset, value);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      hdmi->ops.barrier(hdmi->ops.context);
      ret = hdmi_read(hdmi, window, offset, &actual);
    }
  return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;
}

static int hdmi_fault(struct bcm2711_hdmi_s *hdmi, int error)
{
  hdmi->fault = true;
  hdmi->last_error = error;
  return error;
}

int bcm2711_hdmi_initialize(
  struct bcm2711_hdmi_s *hdmi, const struct bcm2711_hdmi_ops_s *ops,
  unsigned int port, const uintptr_t *bases, const size_t *sizes)
{
  struct bcm2711_hdmi_s local;
  unsigned int window;

  if (hdmi == NULL || ops == NULL || ops->read32 == NULL ||
      (ops->write32 == NULL) != (ops->barrier == NULL) || port >= 2u ||
      bases == NULL || sizes == NULL)
    {
      return -EINVAL;
    }
  if (hdmi->identity != NULL)
    {
      return -EBUSY;
    }
  memset(&local, 0, sizeof(local));
  for (window = 0; window < BCM2711_HDMI_WINDOW_COUNT; window++)
    {
      if (bases[window] == 0u || (bases[window] & 3u) != 0u ||
          sizes[window] == 0u || sizes[window] > SIZE_MAX - bases[window])
        {
          return -EINVAL;
        }
      local.base[window] = bases[window];
      local.size[window] = sizes[window];
    }
  local.ops = *ops;
  local.port = port;
  local.identity = hdmi;
  local.ready = true;
  *hdmi = local;
  return 0;
}

int bcm2711_hdmi_observe(struct bcm2711_hdmi_s *hdmi,
                         struct bcm2711_hdmi_status_s *status)
{
  struct bcm2711_hdmi_status_s local;
  int ret;

  if (!hdmi_linked(hdmi) || status == NULL)
    {
      return -EINVAL;
    }
  if (hdmi->fault)
    {
      return -EUCLEAN;
    }
  if (hdmi->size[BCM2711_HDMI_WINDOW_HDMI] <= HDMI_HOTPLUG + 4u)
    {
      return -EINVAL;
    }
  memset(&local, 0, sizeof(local));
  ret = hdmi_read(hdmi, BCM2711_HDMI_WINDOW_HDMI,
                  HDMI_CORE_REV, &local.core_revision);
  if (ret == 0)
    {
      ret = hdmi_read(hdmi, BCM2711_HDMI_WINDOW_HDMI,
                      HDMI_HOTPLUG, &local.hotplug);
    }
  if (ret < 0)
    {
      return ret;
    }
  local.connected = (local.hotplug & HDMI_HOTPLUG_CONNECTED) != 0u;
  local.observed = true;
  local.reset_applied = hdmi->reset_applied;
  local.fault = hdmi->fault;
  local.last_error = hdmi->last_error;
  hdmi->status = local;
  *status = local;
  return 0;
}

static int hdmi_stop_sequence(struct bcm2711_hdmi_s *hdmi)
{
  uint32_t clock_stop;
  int ret;

  ret = hdmi_write_verify(hdmi, BCM2711_HDMI_WINDOW_HD, HDMI_DVP_CTL, 0u);
  if (ret == 0)
    {
      ret = hdmi_read(hdmi, BCM2711_HDMI_WINDOW_DVP,
                      HDMI_CLOCK_STOP, &clock_stop);
    }
  if (ret == 0)
    {
      ret = hdmi_write_verify(hdmi, BCM2711_HDMI_WINDOW_DVP,
                              HDMI_CLOCK_STOP,
                              clock_stop | HDMI_CLOCK_STOP_PIXEL);
    }
  return ret;
}

int bcm2711_hdmi_reset(struct bcm2711_hdmi_s *hdmi)
{
  int ret;

  if (!hdmi_linked(hdmi))
    {
      return -ENODEV;
    }
  if (hdmi->fault)
    {
      return -EUCLEAN;
    }
  if (hdmi->ops.write32 == NULL || hdmi->ops.barrier == NULL)
    {
      return -ENOTSUP;
    }
  if (hdmi->size[BCM2711_HDMI_WINDOW_HD] < HDMI_DVP_CTL + 4u ||
      hdmi->size[BCM2711_HDMI_WINDOW_DVP] <= HDMI_CLOCK_STOP + 4u)
    {
      return -EINVAL;
    }
  ret = hdmi_stop_sequence(hdmi);
  if (ret < 0)
    {
      return hdmi_fault(hdmi, ret);
    }
  hdmi->reset_applied = true;
  hdmi->last_error = 0;
  return 0;
}

int bcm2711_hdmi_recover_close(struct bcm2711_hdmi_s *hdmi)
{
  int ret;

  if (!hdmi_linked(hdmi))
    {
      return -ENODEV;
    }
  if (!hdmi->fault)
    {
      return 0;
    }
  ret = hdmi_stop_sequence(hdmi);
  if (ret < 0)
    {
      return hdmi_fault(hdmi, ret);
    }
  hdmi->reset_applied = true;
  hdmi->fault = false;
  hdmi->last_error = 0;
  return 0;
}

int bcm2711_hdmi_clock_plan(unsigned int port, uint32_t pixel_hz,
                            struct bcm2711_hdmi_clock_plan_s *plan)
{
  uint32_t maximum;
  uint32_t hsm;

  if (port >= 2u || plan == NULL || pixel_hz == 0u)
    {
      return -EINVAL;
    }
  maximum = port == 0u ? HDMI0_MAX_CLOCK_HZ : HDMI1_MAX_CLOCK_HZ;
  if (pixel_hz > maximum)
    {
      return -ERANGE;
    }
  hsm = (pixel_hz / 100u) * 101u;
  if (hsm < HDMI_HSM_MIN_HZ)
    {
      hsm = HDMI_HSM_MIN_HZ;
    }
  plan->pixel_hz = pixel_hz;
  plan->hsm_hz = hsm;
  plan->bvb_hz = pixel_hz > UINT32_C(297000000) ? UINT32_C(300000000) :
                 pixel_hz > UINT32_C(148500000) ? UINT32_C(150000000) :
                 UINT32_C(75000000);
  return 0;
}

int bcm2711_hdmi_uninitialize(struct bcm2711_hdmi_s *hdmi)
{
  if (!hdmi_linked(hdmi))
    {
      return -ENODEV;
    }
  if (hdmi->fault)
    {
      return -EUCLEAN;
    }
  memset(hdmi, 0, sizeof(*hdmi));
  return 0;
}
