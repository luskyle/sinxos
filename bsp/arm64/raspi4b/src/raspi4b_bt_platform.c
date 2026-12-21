/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_platform.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/barriers.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_bt_platform.h"

#define AUX_GATE_SIZE 8u
#define BT_ON_LINE 0u
#define BT_POWER_SETTLE_US 120000u

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static bool wraps(const void *p, size_t size)
{
  return (uintptr_t)p > UINTPTR_MAX - size;
}

static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static bool valid(struct raspi4b_bt_provider_s *provider)
{
  return provider != NULL && provider->identity == provider && provider->ready;
}

static int check_parent(struct raspi4b_bt_provider_s *provider)
{
  uint32_t observed;
  int ret = normal(provider->ops.parent_hz(provider->ops.context, &observed));
  if (ret < 0)
    {
      return ret;
    }
  return observed == provider->parent_hz ? 0 : -EAGAIN;
}

static int radio_get(struct raspi4b_bt_provider_s *provider, bool *enabled)
{
  return normal(provider->ops.radio_get(provider->ops.context, enabled));
}

static int radio_force_off(struct raspi4b_bt_provider_s *provider)
{
  provider->radio_uncertain = true;
  int set = normal(provider->ops.radio_set(provider->ops.context, false));
  bool on = true;
  int get = radio_get(provider, &on);
  if (get == 0 && !on)
    {
      provider->radio_uncertain = false;
      provider->powered = false;
      return set;
    }
  if (get == 0 && on)
    {
      provider->radio_uncertain = false;
      provider->powered = true;
    }
  return get < 0 ? get : set < 0 ? set : -EIO;
}

static int power_off(struct raspi4b_bt_provider_s *provider)
{
  if (!provider->powered && !provider->radio_uncertain)
    {
      return 0;
    }
  return radio_force_off(provider);
}

static int gate_read(void *context, unsigned int offset, uint32_t *value)
{
  struct raspi4b_bt_provider_s *provider = context;
  return provider->ops.gate_read(provider->ops.context, offset, value);
}

static int gate_write(void *context, unsigned int offset, uint32_t value)
{
  struct raspi4b_bt_provider_s *provider = context;
  return provider->ops.gate_write(provider->ops.context, offset, value);
}

static void gate_barrier(void *context)
{
  struct raspi4b_bt_provider_s *provider = context;
  provider->ops.barrier(provider->ops.context);
}

static int board_gate_read(void *context, unsigned int offset, uint32_t *value)
{
  struct raspi4b_bt_provider_s *provider = context;
  if (provider == NULL || provider->board_aux == NULL || value == NULL ||
      offset != BCM2835_AUX_GATE_REGISTER)
    {
      return -EINVAL;
    }
  *value = provider->board_aux[offset / sizeof(uint32_t)];
  return 0;
}

static int board_gate_write(void *context, unsigned int offset, uint32_t value)
{
  struct raspi4b_bt_provider_s *provider = context;
  if (provider == NULL || provider->board_aux == NULL ||
      offset != BCM2835_AUX_GATE_REGISTER)
    {
      return -EINVAL;
    }
  provider->board_aux[offset / sizeof(uint32_t)] = value;
  return 0;
}

static void board_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static int board_parent_hz(void *context, uint32_t *value)
{
  struct raspi4b_bt_provider_s *provider = context;
  struct bcm2711_cprman_clock_info_s info;
  if (provider == NULL || value == NULL || provider->board_cprman == NULL ||
      provider->board_cprman->fault)
    {
      return -EUCLEAN;
    }
  int ret = bcm2711_cprman_get_clock(provider->board_cprman,
                                      BCM2711_CPRMAN_CLOCK_VPU, &info);
  if (ret == 0 && (!info.enabled || info.rate_hz == 0 ||
                   info.rate_hz > UINT32_MAX))
    {
      ret = -ENODATA;
    }
  if (ret == 0)
    {
      *value = (uint32_t)info.rate_hz;
    }
  return ret;
}

static int board_radio_get(void *context, bool *enabled)
{
  struct raspi4b_bt_provider_s *provider = context;
  return provider == NULL ? -EINVAL :
    bcm2835_firmware_gpio_get_state(&provider->board_gpio, BT_ON_LINE,
                                    enabled);
}

static int board_radio_set(void *context, bool enabled)
{
  struct raspi4b_bt_provider_s *provider = context;
  return provider == NULL ? -EINVAL :
    bcm2835_firmware_gpio_set_state(&provider->board_gpio, BT_ON_LINE,
                                    enabled);
}

static void board_delay_us(void *context, uint32_t microseconds)
{
  (void)context;
  up_udelay(microseconds);
}

static int acquire(void *context,
                   const struct raspi4b_bt_resources_s *resources,
                   uint32_t *aux_clock_hz)
{
  struct raspi4b_bt_provider_s *provider = context;
  if (!valid(provider) || resources == NULL || aux_clock_hz == NULL)
    {
      return -EINVAL;
    }
  if (provider->held || provider->gates.identity != NULL ||
      provider->radio_uncertain)
    {
      return -EBUSY;
    }
  if (resources->aux_base != provider->aux_base ||
      resources->aux_size != provider->aux_size ||
      provider->aux_size != AUX_GATE_SIZE)
    {
      return -EINVAL;
    }
  int ret = check_parent(provider);
  if (ret < 0)
    {
      return ret;
    }

  struct bcm2835_aux_gate_ops_s gate_ops =
    {gate_read, gate_write, gate_barrier, provider};
  ret = normal(bcm2835_aux_gate_initialize(&provider->gates, &gate_ops));
  if (ret < 0)
    {
      return ret;
    }
  provider->held = true;

  bool on;
  ret = radio_get(provider, &on);
  if (ret < 0)
    {
      int cleanup = radio_force_off(provider);
      return cleanup < 0 ? -EUCLEAN : ret;
    }
  if (on)
    {
      ret = radio_force_off(provider);
      if (ret < 0)
        {
          return ret;
        }
    }
  else
    {
      provider->powered = false;
      provider->radio_uncertain = false;
    }

  ret = normal(bcm2835_aux_gate_acquire(&provider->gates,
                                         &provider->uart_gate,
                                         BCM2835_AUX_UART_GATE));
  if (ret == 0)
    {
      ret = normal(bcm2835_aux_gate_enable(&provider->uart_gate));
    }
  if (ret == 0)
    {
      ret = check_parent(provider);
    }
  if (ret < 0)
    {
      return ret;
    }
  *aux_clock_hz = provider->parent_hz;
  return 0;
}

static int power_on(void *context)
{
  struct raspi4b_bt_provider_s *provider = context;
  if (!valid(provider) || !provider->held)
    {
      return -ENODEV;
    }
  if (provider->powered || provider->radio_uncertain || provider->gates.fault ||
      !provider->uart_gate.active || !provider->uart_gate.enabled)
    {
      return -EUCLEAN;
    }
  int ret = check_parent(provider);
  if (ret < 0)
    {
      return ret;
    }

  provider->radio_uncertain = true;
  int set = normal(provider->ops.radio_set(provider->ops.context, true));
  bool on = false;
  int get = radio_get(provider, &on);
  if (set == 0 && get == 0 && !on)
    {
      provider->powered = false;
      provider->radio_uncertain = false;
      return -EIO;
    }
  if (get == 0)
    {
      provider->powered = on;
      provider->radio_uncertain = false;
    }
  if (set < 0 || get < 0 || !on)
    {
      return get < 0 ? get : set < 0 ? set : -EIO;
    }

  provider->ops.delay_us(provider->ops.context, BT_POWER_SETTLE_US);
  ret = check_parent(provider);
  if (ret < 0)
    {
      int cleanup = radio_force_off(provider);
      return cleanup < 0 ? -EUCLEAN : ret;
    }
  return 0;
}

static int power_off_callback(void *context)
{
  struct raspi4b_bt_provider_s *provider = context;
  if (!valid(provider) || !provider->held)
    {
      return -ENODEV;
    }
  return power_off(provider);
}

static int release(void *context)
{
  struct raspi4b_bt_provider_s *provider = context;
  if (!valid(provider))
    {
      return -ENODEV;
    }
  if (!provider->held)
    {
      return provider->gates.identity == NULL ? 0 : -EUCLEAN;
    }
  int ret = power_off(provider);
  if (ret < 0)
    {
      return ret;
    }
  if (provider->uart_gate.active)
    {
      if (provider->gates.fault)
        {
          ret = normal(bcm2835_aux_gate_recover_release(
                         &provider->uart_gate));
        }
      else
        {
          ret = normal(bcm2835_aux_gate_restore(&provider->uart_gate));
          if (ret == 0)
            {
              ret = normal(bcm2835_aux_gate_release(&provider->uart_gate));
            }
        }
      if (ret < 0)
        {
          return ret;
        }
    }
  if (provider->gates.identity != NULL)
    {
      ret = normal(bcm2835_aux_gate_uninitialize(&provider->gates));
      if (ret < 0)
        {
          return ret;
        }
    }
  provider->held = false;
  provider->powered = false;
  provider->radio_uncertain = false;
  return 0;
}

int raspi4b_bt_provider_initialize(
  struct raspi4b_bt_provider_s *provider,
  const struct raspi4b_bt_provider_config_s *config)
{
  if (provider == NULL || config == NULL || wraps(config, sizeof(*config)) ||
      overlaps(config, sizeof(*config), provider, sizeof(*provider)) ||
      provider->identity != NULL)
    {
      return -EINVAL;
    }
  if (config->aux_base == 0 || (config->aux_base & 3u) != 0 ||
      config->aux_size != AUX_GATE_SIZE || !config->parent_hz ||
      !config->ops.gate_read || !config->ops.gate_write ||
      !config->ops.barrier || !config->ops.parent_hz ||
      !config->ops.radio_get || !config->ops.radio_set ||
      !config->ops.delay_us)
    {
      return -EINVAL;
    }
  struct raspi4b_bt_provider_s result;
  memset(&result, 0, sizeof(result));
  result.aux_base = config->aux_base;
  result.aux_size = config->aux_size;
  result.parent_hz = config->parent_hz;
  result.ops = config->ops;
  result.identity = provider;
  result.ready = true;
  *provider = result;
  return 0;
}

int raspi4b_bt_provider_initialize_board(
  struct raspi4b_bt_provider_s *provider,
  uintptr_t aux_base, struct bcm2711_cprman_s *cprman,
  const struct bcm2835_firmware_gpio_s *gpio, uint32_t parent_hz)
{
  if (provider == NULL || aux_base == 0 || cprman == NULL || gpio == NULL ||
      !parent_hz)
    {
      return -EINVAL;
    }
  struct raspi4b_bt_provider_config_s config =
  {
    .aux_base = aux_base,
    .aux_size = AUX_GATE_SIZE,
    .parent_hz = parent_hz,
    .ops =
    {
      .gate_read = board_gate_read,
      .gate_write = board_gate_write,
      .barrier = board_barrier,
      .parent_hz = board_parent_hz,
      .radio_get = board_radio_get,
      .radio_set = board_radio_set,
      .delay_us = board_delay_us,
      .context = provider
    }
  };
  int ret = raspi4b_bt_provider_initialize(provider, &config);
  if (ret == 0)
    {
      provider->board_aux = (volatile uint32_t *)aux_base;
      provider->board_cprman = cprman;
      provider->board_gpio = *gpio;
    }
  return ret;
}

int raspi4b_bt_provider_platform(struct raspi4b_bt_provider_s *provider,
                                 struct raspi4b_bt_platform_s *platform)
{
  if (!valid(provider) || platform == NULL)
    {
      return -EINVAL;
    }
  platform->acquire = acquire;
  platform->power_on = power_on;
  platform->power_off = power_off_callback;
  platform->release = release;
  platform->context = provider;
  return 0;
}
