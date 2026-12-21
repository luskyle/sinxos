/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_clock.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_i2s_clock.h"

int raspi4b_i2s_clock_configure(struct raspi4b_i2s_clock_s *clock,
                                uint32_t parent_hz, unsigned int source,
                                const struct bcm2711_pcm_clock_ops_s *ops)
{
  if (clock == NULL || ops == NULL || ops->read == NULL ||
      ops->write == NULL || ops->barrier == NULL || ops->relax == NULL ||
      parent_hz == 0 || (source != 1u && source != 6u))
    {
      return -EINVAL;
    }
  if (clock->held || clock->pcm.identity != NULL)
    {
      return -EBUSY;
    }
  clock->ops = *ops;
  clock->parent_hz = parent_hz;
  clock->source = source;
  clock->configured = true;
  clock->cleanup_error = 0;
  return 0;
}

int raspi4b_i2s_clock_acquire(void *context,
                              const struct raspi4b_i2s_resources_s *resources)
{
  struct raspi4b_i2s_clock_s *clock = context;
  if (clock == NULL || resources == NULL)
    {
      return -EINVAL;
    }
  if (resources->clock_id != 31u)
    {
      return -ENODEV;
    }
  if (!clock->configured || clock->held || clock->pcm.identity != NULL)
    {
      return clock->held ? -EBUSY : -ENODEV;
    }
  int ret = bcm2711_pcm_clock_initialize(&clock->pcm, &clock->ops,
                                         clock->parent_hz, clock->source);
  if (ret == 0)
    {
      clock->held = true;
      clock->cleanup_error = 0;
    }
  return ret;
}

int raspi4b_i2s_clock_set_rate(void *context, uint32_t requested_hz,
                               uint32_t *actual_hz)
{
  struct raspi4b_i2s_clock_s *clock = context;
  if (clock == NULL || actual_hz == NULL)
    {
      return -EINVAL;
    }
  if (!clock->held || clock->pcm.identity == NULL)
    {
      return -ENODEV;
    }
  return bcm2711_pcm_clock_set_rate(&clock->pcm, requested_hz, actual_hz);
}

int raspi4b_i2s_clock_release(void *context)
{
  struct raspi4b_i2s_clock_s *clock = context;
  if (clock == NULL)
    {
      return -EINVAL;
    }
  if (!clock->held)
    {
      return 0;
    }
  int ret = 0;
  if (clock->pcm.fault)
    {
      ret = bcm2711_pcm_clock_recover(&clock->pcm);
    }
  if (ret == 0 && clock->pcm.active)
    {
      ret = bcm2711_pcm_clock_stop(&clock->pcm);
    }
  if (ret == 0)
    {
      ret = bcm2711_pcm_clock_restore(&clock->pcm);
    }
  if (ret == 0)
    {
      ret = bcm2711_pcm_clock_uninitialize(&clock->pcm);
    }
  if (ret < 0)
    {
      clock->cleanup_error = ret;
      return -EUCLEAN;
    }
  clock->held = false;
  clock->cleanup_error = 0;
  return 0;
}
