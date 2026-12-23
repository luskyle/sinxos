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

int bcm2711_hdmi_initialize(
  struct bcm2711_hdmi_s *hdmi, const struct bcm2711_hdmi_ops_s *ops,
  unsigned int port, const uintptr_t *bases, const size_t *sizes)
{
  struct bcm2711_hdmi_s local;
  unsigned int window;

  if (hdmi == NULL || ops == NULL || ops->read32 == NULL || port >= 2u ||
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
  hdmi->status = local;
  *status = local;
  return 0;
}

int bcm2711_hdmi_uninitialize(struct bcm2711_hdmi_s *hdmi)
{
  if (!hdmi_linked(hdmi))
    {
      return -ENODEV;
    }
  memset(hdmi, 0, sizeof(*hdmi));
  return 0;
}
