/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "raspi4b_rpivid.h"

struct rpivid_read_context_s
{
  const struct raspi4b_rpivid_ops_s *ops;
  void *context;
};

static int rpivid_read_adapter(void *context, uintptr_t base, uint32_t offset,
                               uint32_t *value)
{
  struct rpivid_read_context_s *adapter = context;

  return adapter->ops->read32(adapter->context, base, offset, value);
}

static int rpivid_clock_snapshot(const struct raspi4b_rpivid_ops_s *ops,
                                 void *context, bool *enabled)
{
  int ret = ops->clock_state(context, RASPI4B_RPIVID_CLOCK_ID, enabled);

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

int raspi4b_rpivid_probe(
  const struct raspi4b_rpivid_resources_s *resources,
  const struct raspi4b_rpivid_ops_s *ops, void *context,
  struct raspi4b_rpivid_probe_result_s *result)
{
  static const struct bcm2711_rpivid_ops_s read_ops =
    {
      .read32 = rpivid_read_adapter
    };
  struct raspi4b_rpivid_probe_result_s local;
  struct rpivid_read_context_s adapter;
  int ret;

  if (resources == NULL || ops == NULL || ops->clock_state == NULL ||
      ops->read32 == NULL || result == NULL ||
      resources->intc_base != RASPI4B_RPIVID_INTC_ADDRESS ||
      resources->hevc_base != RASPI4B_RPIVID_HEVC_ADDRESS ||
      resources->intc_size != RASPI4B_RPIVID_INTC_SIZE ||
      resources->hevc_size != RASPI4B_RPIVID_HEVC_SIZE ||
      resources->irq != RASPI4B_RPIVID_IRQ ||
      resources->clock_id != RASPI4B_RPIVID_CLOCK_ID)
    {
      return -EINVAL;
    }

  memset(&local, 0, sizeof(local));
  ret = rpivid_clock_snapshot(ops, context,
                              &local.clock_enabled_before);
  if (ret < 0)
    {
      return ret;
    }

  adapter.ops = ops;
  adapter.context = context;
  ret = bcm2711_rpivid_read_identity(&read_ops, &adapter,
                                     resources->intc_base,
                                     resources->hevc_base,
                                     &local.identity);
  if (ret < 0)
    {
      return ret;
    }

  ret = rpivid_clock_snapshot(ops, context, &local.clock_enabled_after);
  if (ret == -EAGAIN)
    {
      return -EUCLEAN;
    }
  if (ret < 0)
    {
      return ret;
    }
  if (!local.clock_enabled_before || !local.clock_enabled_after)
    {
      return -EUCLEAN;
    }

  *result = local;
  return 0;
}
