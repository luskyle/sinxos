/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_vpu_clock.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_i2c_vpu_clock.h"

static bool valid(const struct raspi4b_i2c_vpu_clock_s *adapter)
{
  return adapter != NULL && adapter->identity == adapter &&
         adapter->cprman != NULL && adapter->cprman->identity ==
         adapter->cprman;
}

static int observe(struct raspi4b_i2c_vpu_clock_s *adapter)
{
  struct bcm2711_cprman_clock_info_s info;
  int ret;
  if (adapter->cprman->fault)
    {
      adapter->fault = true;
      return -EIO;
    }
  ret = bcm2711_cprman_get_clock(adapter->cprman,
                                 BCM2711_CPRMAN_CLOCK_VPU, &info);
  if (ret < 0)
    {
      adapter->fault = true;
      return ret;
    }
  if (!info.enabled || info.source == 0 || info.parent_hz == 0 ||
      info.rate_hz == 0 || info.rate_hz > UINT32_MAX ||
      info.rate_hz < adapter->minimum_hz ||
      info.rate_hz > adapter->maximum_hz)
    {
      adapter->fault = true;
      return -ERANGE;
    }
  adapter->observed_hz = (uint32_t)info.rate_hz;
  return 0;
}

static int vpu_acquire(void *context,
                       const struct raspi4b_i2c_resources_s *resources,
                       struct raspi4b_i2c_clock_range_s *range)
{
  struct raspi4b_i2c_vpu_clock_s *adapter = context;
  if (!valid(adapter) || resources == NULL || range == NULL ||
      resources->clock_id != BCM2711_CPRMAN_CLOCK_VPU)
    {
      return -EINVAL;
    }
  if (adapter->acquired)
    {
      return -EBUSY;
    }
  int ret = observe(adapter);
  if (ret < 0)
    {
      return ret;
    }
  adapter->acquired = true;
  adapter->fault = false;
  range->minimum_hz = adapter->minimum_hz;
  range->maximum_hz = adapter->maximum_hz;
  return 0;
}

static int vpu_release(void *context)
{
  struct raspi4b_i2c_vpu_clock_s *adapter = context;
  if (!valid(adapter) || !adapter->acquired)
    {
      return -EINVAL;
    }
  int ret = observe(adapter);
  if (ret < 0)
    {
      return ret == -ERANGE ? -EUCLEAN : ret;
    }
  adapter->acquired = false;
  adapter->fault = false;
  return 0;
}

int raspi4b_i2c_vpu_clock_initialize(
  struct raspi4b_i2c_vpu_clock_s *adapter,
  struct bcm2711_cprman_s *cprman,
  uint32_t minimum_hz, uint32_t maximum_hz)
{
  if (adapter == NULL || cprman == NULL || cprman->identity != cprman ||
      cprman->base == NULL || cprman->oscillator_hz == 0 ||
      minimum_hz == 0 || minimum_hz > maximum_hz)
    {
      return -EINVAL;
    }
  if (adapter->identity != NULL)
    {
      return -EBUSY;
    }
  memset(adapter, 0, sizeof(*adapter));
  adapter->identity = adapter;
  adapter->cprman = cprman;
  adapter->minimum_hz = minimum_hz;
  adapter->maximum_hz = maximum_hz;
  adapter->platform.acquire = vpu_acquire;
  adapter->platform.release = vpu_release;
  adapter->platform.context = adapter;
  return 0;
}
