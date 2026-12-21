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

static int uart_bit(const struct raspi4b_uart_resources_s *resources)
{
  if (resources == NULL || resources->uart < 2u || resources->uart > 5u ||
      resources->clock_id != BCM2711_CPRMAN_CLOCK_UART ||
      resources->apb_clock_id != BCM2711_CPRMAN_CLOCK_VPU)
    {
      return -EINVAL;
    }
  return 1 << (resources->uart - 2u);
}

static void update_acquired(struct raspi4b_uart_clock_s *adapter)
{
  adapter->acquired = adapter->acquired_mask != 0;
  if (!adapter->acquired)
    {
      adapter->acquired_uart_hz = 0;
    }
}

static int observe_apb(struct raspi4b_uart_clock_s *adapter,
                       uint32_t *observed)
{
  return raspi4b_vpu_range_observe(adapter->cprman,
                                   adapter->apb_minimum_hz,
                                   adapter->apb_maximum_hz, observed);
}

static int acquire_first(struct raspi4b_uart_clock_s *adapter,
                         unsigned int uart, unsigned int bit,
                         uint32_t *uart_clock_hz)
{
  uint32_t observed;
  uint32_t actual;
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
          adapter->cprman_held = true;
          adapter->acquired_mask = bit;
          adapter->fault = true;
          update_acquired(adapter);
        }
      return ret;
    }
  adapter->cprman_held = true;
  adapter->acquired_mask = bit;
  adapter->acquired_uart_hz = actual;
  adapter->observed_apb_hz = observed;
  update_acquired(adapter);
  if (actual == 0)
    {
      ret = -ERANGE;
      goto rollback;
    }
  ret = observe_apb(adapter, &observed);
  if (ret < 0)
    {
      goto rollback;
    }
  adapter->observed_apb_hz = observed;
  *uart_clock_hz = actual;
  return 0;

rollback:
  {
    int cleanup = bcm2711_cprman_release_clock(adapter->cprman);
    if (cleanup == 0)
      {
        adapter->cprman_held = false;
        adapter->acquired_mask = 0;
        adapter->reconcile_uart = uart;
        update_acquired(adapter);
      }
    adapter->fault = true;
    return ret;
  }
}

static int clock_acquire(void *context,
                         const struct raspi4b_uart_resources_s *resources,
                         uint32_t *uart_clock_hz)
{
  struct raspi4b_uart_clock_s *adapter = context;
  if (!valid(adapter) || resources == NULL || uart_clock_hz == NULL)
    {
      return -EINVAL;
    }
  int bit = uart_bit(resources);
  if (bit < 0)
    {
      return bit;
    }
  if (adapter->fault)
    {
      return -EUCLEAN;
    }
  if ((adapter->acquired_mask & (unsigned int)bit) != 0)
    {
      return -EBUSY;
    }
  if (!adapter->cprman_held)
    {
      return acquire_first(adapter, resources->uart, (unsigned int)bit,
                           uart_clock_hz);
    }
  if (!adapter->cprman->leased || adapter->cprman->fault)
    {
      adapter->fault = true;
      return -EUCLEAN;
    }
  uint32_t before;
  uint32_t after;
  int ret = observe_apb(adapter, &before);
  if (ret == 0)
    {
      ret = observe_apb(adapter, &after);
    }
  if (ret < 0)
    {
      adapter->fault = true;
      return ret;
    }
  adapter->observed_apb_hz = after;
  adapter->acquired_mask |= (unsigned int)bit;
  update_acquired(adapter);
  *uart_clock_hz = adapter->acquired_uart_hz;
  return 0;
}

static int reconcile_release(struct raspi4b_uart_clock_s *adapter,
                             unsigned int uart)
{
  uint32_t observed;
  if (!adapter->fault || adapter->acquired_mask != 0 ||
      adapter->reconcile_uart != uart)
    {
      return -EUCLEAN;
    }
  int ret = observe_apb(adapter, &observed);
  if (ret < 0)
    {
      return ret;
    }
  adapter->observed_apb_hz = observed;
  adapter->reconcile_uart = 0;
  adapter->fault = false;
  return 0;
}

static int remove_shared_consumer(struct raspi4b_uart_clock_s *adapter,
                                  unsigned int bit)
{
  uint32_t before;
  uint32_t after;
  int ret = observe_apb(adapter, &before);
  if (ret == 0)
    {
      ret = observe_apb(adapter, &after);
    }
  if (ret < 0)
    {
      adapter->fault = true;
      return ret;
    }
  adapter->observed_apb_hz = after;
  adapter->acquired_mask &= ~bit;
  adapter->fault = false;
  update_acquired(adapter);
  return 0;
}

static int release_last(struct raspi4b_uart_clock_s *adapter,
                        unsigned int bit, unsigned int uart)
{
  uint32_t observed;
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
  adapter->cprman_held = false;
  adapter->acquired_mask &= ~bit;
  adapter->reconcile_uart = uart;
  update_acquired(adapter);
  ret = observe_apb(adapter, &observed);
  if (ret < 0)
    {
      adapter->fault = true;
      return ret;
    }
  adapter->observed_apb_hz = observed;
  adapter->reconcile_uart = 0;
  adapter->fault = false;
  return 0;
}

static int clock_release(void *context,
                         const struct raspi4b_uart_resources_s *resources)
{
  struct raspi4b_uart_clock_s *adapter = context;
  if (!valid(adapter) || resources == NULL)
    {
      return -EINVAL;
    }
  int bit = uart_bit(resources);
  if (bit < 0)
    {
      return bit;
    }
  if ((adapter->acquired_mask & (unsigned int)bit) == 0)
    {
      return adapter->fault ? reconcile_release(adapter, resources->uart) : 0;
    }
  if ((adapter->acquired_mask & ~(unsigned int)bit) != 0)
    {
      return remove_shared_consumer(adapter, (unsigned int)bit);
    }
  return release_last(adapter, (unsigned int)bit, resources->uart);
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
