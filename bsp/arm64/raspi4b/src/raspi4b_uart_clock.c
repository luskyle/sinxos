/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_clock.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_uart_clock.h"
#include "raspi4b_vpu_range.h"

static bool valid(const struct raspi4b_uart_clock_s *adapter)
{
  return adapter != NULL && adapter->identity == adapter &&
         adapter->cprman != NULL;
}

static int observe_apb(struct raspi4b_uart_clock_s *adapter,
                       uint32_t *observed)
{
  return raspi4b_vpu_range_observe(adapter->cprman,
                                   adapter->apb_minimum_hz,
                                   adapter->apb_maximum_hz, observed);
}

static int clock_acquire(void *context,
                         const struct raspi4b_uart_resources_s *resources,
                         uint32_t *uart_clock_hz)
{
  struct raspi4b_uart_clock_s *adapter = context;
  uint32_t observed;
  uint32_t actual;
  if (!valid(adapter) || resources == NULL || uart_clock_hz == NULL ||
      resources->clock_id != BCM2711_CPRMAN_CLOCK_UART ||
      resources->apb_clock_id != BCM2711_CPRMAN_CLOCK_VPU)
    {
      return -EINVAL;
    }
  if (adapter->fault)
    {
      return -EUCLEAN;
    }
  if (adapter->acquired)
    {
      return -EBUSY;
    }
  if (adapter->cprman->fault)
    {
      return -EIO;
    }
  if (adapter->cprman->leased)
    {
      return -EBUSY;
    }
  int ret = observe_apb(adapter, &observed);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2711_cprman_acquire_fixed_clock(adapter->cprman,
                                          BCM2711_CPRMAN_CLOCK_UART,
                                          adapter->maximum_uart_hz, &actual);
  if (ret < 0)
    {
      if (adapter->cprman->leased)
        {
          adapter->acquired = true;
          adapter->fault = true;
        }
      return ret;
    }
  adapter->acquired = true;
  adapter->acquired_uart_hz = actual;
  adapter->observed_apb_hz = observed;
  if (actual == 0)
    {
      int cleanup = bcm2711_cprman_release_clock(adapter->cprman);
      if (cleanup == 0)
        {
          adapter->acquired = false;
          adapter->acquired_uart_hz = 0;
        }
      adapter->fault = true;
      return -ERANGE;
    }
  ret = observe_apb(adapter, &observed);
  if (ret < 0)
    {
      int cleanup = bcm2711_cprman_release_clock(adapter->cprman);
      if (cleanup == 0)
        {
          adapter->acquired = false;
          adapter->acquired_uart_hz = 0;
        }
      adapter->fault = true;
      return ret;
    }
  adapter->observed_apb_hz = observed;
  *uart_clock_hz = actual;
  return 0;
}

static int clock_release(void *context)
{
  struct raspi4b_uart_clock_s *adapter = context;
  uint32_t observed;
  if (!valid(adapter))
    {
      return -EINVAL;
    }
  if (!adapter->acquired)
    {
      if (!adapter->fault)
        {
          return 0;
        }
      int ret = observe_apb(adapter, &observed);
      if (ret < 0)
        {
          return ret;
        }
      adapter->observed_apb_hz = observed;
      adapter->fault = false;
      return 0;
    }
  int ret = observe_apb(adapter, &observed);
  if (ret < 0)
    {
      adapter->fault = true;
      return ret;
    }
  adapter->observed_apb_hz = observed;
  ret = bcm2711_cprman_release_clock(adapter->cprman);
  if (ret < 0)
    {
      adapter->fault = true;
      return ret;
    }
  adapter->acquired = false;
  adapter->acquired_uart_hz = 0;
  ret = observe_apb(adapter, &observed);
  if (ret < 0)
    {
      adapter->fault = true;
      return ret;
    }
  adapter->observed_apb_hz = observed;
  adapter->fault = false;
  return 0;
}

int raspi4b_uart_clock_initialize(struct raspi4b_uart_clock_s *adapter,
                                  struct bcm2711_cprman_s *cprman,
                                  uint32_t maximum_uart_hz,
                                  uint32_t apb_minimum_hz,
                                  uint32_t apb_maximum_hz)
{
  if (adapter == NULL || cprman == NULL || cprman->identity != cprman ||
      cprman->base == NULL || cprman->oscillator_hz == 0 ||
      maximum_uart_hz == 0 || apb_minimum_hz == 0 ||
      apb_minimum_hz > apb_maximum_hz)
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
  adapter->maximum_uart_hz = maximum_uart_hz;
  adapter->apb_minimum_hz = apb_minimum_hz;
  adapter->apb_maximum_hz = apb_maximum_hz;
  adapter->platform = (struct raspi4b_uart_platform_s)
    { clock_acquire, clock_release, adapter };
  return 0;
}
