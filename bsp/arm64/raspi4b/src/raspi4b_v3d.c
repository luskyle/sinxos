/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "raspi4b_v3d.h"

struct v3d_read_context_s
{
  const struct raspi4b_v3d_ops_s *ops;
  void *context;
};

static int v3d_read_adapter(void *context, uintptr_t base, uint32_t offset,
                            uint32_t *value)
{
  struct v3d_read_context_s *adapter = context;

  return adapter->ops->read32(adapter->context, base, offset, value);
}

static int v3d_power_snapshot(const struct raspi4b_v3d_ops_s *ops,
                              void *context, bool *on)
{
  bool exists = false;
  int ret;

  ret = ops->power_state(context, RASPI4B_V3D_POWER_DOMAIN, on, &exists);
  if (ret > 0)
    {
      return -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  if (!exists)
    {
      return -ENODEV;
    }
  return *on ? 0 : -EAGAIN;
}

static int v3d_clock_snapshot(const struct raspi4b_v3d_ops_s *ops,
                              void *context, bool *enabled)
{
  int ret = ops->clock_state(context, RASPI4B_V3D_CLOCK_ID, enabled);

  if (ret > 0)
    {
      return -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  return *enabled ? 0 : -EAGAIN;
}

int raspi4b_v3d_probe(const struct raspi4b_v3d_resources_s *resources,
                      const struct raspi4b_v3d_ops_s *ops, void *context,
                      struct raspi4b_v3d_probe_result_s *result)
{
  static const struct bcm2711_v3d_ops_s read_ops =
    {
      .read32 = v3d_read_adapter
    };
  struct raspi4b_v3d_probe_result_s local;
  struct v3d_read_context_s adapter;
  int ret;

  if (resources == NULL || ops == NULL || ops->power_state == NULL ||
      ops->clock_state == NULL || ops->read32 == NULL || result == NULL ||
      resources->hub_base != RASPI4B_V3D_HUB_ADDRESS ||
      resources->core_base != RASPI4B_V3D_CORE0_ADDRESS ||
      resources->hub_size != RASPI4B_V3D_WINDOW_SIZE ||
      resources->core_size != RASPI4B_V3D_WINDOW_SIZE ||
      resources->irq != RASPI4B_V3D_IRQ ||
      resources->clock_id != RASPI4B_V3D_CLOCK_ID ||
      resources->power_domain != RASPI4B_V3D_POWER_DOMAIN ||
      resources->reset_id != RASPI4B_V3D_RESET_ID)
    {
      return -EINVAL;
    }

  memset(&local, 0, sizeof(local));
  ret = v3d_power_snapshot(ops, context, &local.power_on_before);
  if (ret < 0)
    {
      return ret;
    }
  ret = v3d_clock_snapshot(ops, context, &local.clock_enabled_before);
  if (ret < 0)
    {
      return ret;
    }

  adapter.ops = ops;
  adapter.context = context;
  ret = bcm2711_v3d_read_identity(&read_ops, &adapter,
                                  resources->hub_base,
                                  resources->core_base,
                                  &local.identity);
  if (ret < 0)
    {
      return ret;
    }

  ret = v3d_power_snapshot(ops, context, &local.power_on_after);
  if (ret == -EAGAIN)
    {
      return -EUCLEAN;
    }
  if (ret < 0)
    {
      return ret;
    }
  ret = v3d_clock_snapshot(ops, context,
                           &local.clock_enabled_after);
  if (ret == -EAGAIN)
    {
      return -EUCLEAN;
    }
  if (ret < 0)
    {
      return ret;
    }

  if (!local.power_on_before || !local.power_on_after ||
      !local.clock_enabled_before || !local.clock_enabled_after)
    {
      return -EUCLEAN;
    }

  *result = local;
  return 0;
}
