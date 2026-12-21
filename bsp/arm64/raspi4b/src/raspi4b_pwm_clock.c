/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pwm_clock.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_pwm_clock.h"

static bool valid(const struct raspi4b_pwm_clock_s *adapter)
{
  return adapter != NULL && adapter->identity == adapter &&
         adapter->cprman != NULL;
}

static int pwm_clock_acquire(void *context,
                             const struct raspi4b_pwm_resources_s *resources,
                             uint32_t *parent_hz)
{
  struct raspi4b_pwm_clock_s *adapter = context;
  uint32_t actual;
  if (!valid(adapter) || resources == NULL || parent_hz == NULL ||
      resources->clock_id != BCM2711_CPRMAN_CLOCK_PWM)
    {
      return -EINVAL;
    }
  if (adapter->acquired)
    {
      return -EBUSY;
    }
  int ret = bcm2711_cprman_acquire_fixed_clock(adapter->cprman,
                                               BCM2711_CPRMAN_CLOCK_PWM,
                                               adapter->max_rate_hz, &actual);
  if (ret < 0)
    {
      return ret;
    }
  adapter->acquired_hz = actual;
  adapter->acquired = true;
  *parent_hz = actual;
  return 0;
}

static int pwm_clock_release(void *context)
{
  struct raspi4b_pwm_clock_s *adapter = context;
  if (!valid(adapter))
    {
      return -EINVAL;
    }
  if (!adapter->acquired)
    {
      return -EINVAL;
    }
  int ret = bcm2711_cprman_release_clock(adapter->cprman);
  if (ret < 0)
    {
      return ret;
    }
  adapter->acquired_hz = 0;
  adapter->acquired = false;
  return 0;
}

int raspi4b_pwm_clock_initialize(struct raspi4b_pwm_clock_s *adapter,
                                 struct bcm2711_cprman_s *cprman,
                                 uint32_t max_rate_hz)
{
  if (adapter == NULL || cprman == NULL || cprman->identity != cprman ||
      cprman->base == NULL || cprman->oscillator_hz == 0 || max_rate_hz == 0)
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
  adapter->max_rate_hz = max_rate_hz;
  adapter->platform.acquire = pwm_clock_acquire;
  adapter->platform.release = pwm_clock_release;
  adapter->platform.context = adapter;
  return 0;
}
