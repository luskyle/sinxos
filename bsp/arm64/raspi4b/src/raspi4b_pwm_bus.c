/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pwm_bus.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_pwm_bus.h"

static int normal(int ret) { return ret > 0 ? -EIO : ret; }
static bool valid(struct raspi4b_pwm_bus_s *bus)
{ return bus != NULL && bus->identity == bus; }
static bool wraps(const void *p, size_t size)
{ return (uintptr_t)p > UINTPTR_MAX - size; }
static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static int io_read(void *context, unsigned int offset, uint32_t *value)
{
  struct raspi4b_pwm_bus_s *bus = context;
  return bus->io.read(bus->io.context, offset, value);
}

static int io_write(void *context, unsigned int offset, uint32_t value)
{
  struct raspi4b_pwm_bus_s *bus = context;
  return bus->io.write(bus->io.context, offset, value);
}

static void io_barrier(void *context)
{
  struct raspi4b_pwm_bus_s *bus = context;
  bus->io.barrier(bus->io.context);
}

static int close_resources(struct raspi4b_pwm_bus_s *bus, bool recover)
{
  int ret;
  bus->ready = false;
  if (bus->core.identity != NULL)
    {
      if (bus->core.fault)
        {
          if (!recover)
            {
              return -EUCLEAN;
            }
          ret = normal(bcm2711_pwm_recover(&bus->core));
          if (ret < 0)
            {
              return ret;
            }
        }
      else
        {
          ret = normal(bcm2711_pwm_restore(&bus->core));
          if (ret < 0)
            {
              return ret;
            }
        }
      ret = normal(bcm2711_pwm_uninitialize(&bus->core));
      if (ret < 0)
        {
          return ret;
        }
    }
  if (bus->pins.active)
    {
      if (!recover)
        {
          ret = normal(bcm2711_pinctrl_check(&bus->pins));
          if (ret < 0)
            {
              return ret;
            }
        }
      ret = normal(bcm2711_pinctrl_restore(&bus->pins));
      if (ret == 0)
        {
          ret = normal(bcm2711_pinctrl_release(&bus->pins));
        }
      if (ret < 0)
        {
          return ret;
        }
    }
  if (bus->platform_started)
    {
      ret = normal(bus->platform.release(bus->platform.context));
      if (ret < 0)
        {
          return ret;
        }
      bus->platform_started = false;
    }
  return 0;
}

static int close_bus(struct raspi4b_pwm_bus_s *bus, bool recover)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus))
    {
      return -ENODEV;
    }
  if (bus->fault && !recover)
    {
      return -EUCLEAN;
    }
  int ret = close_resources(bus, recover);
  if (ret < 0)
    {
      bus->cleanup_error = ret;
      bus->fault = true;
      return -EUCLEAN;
    }
  memset(bus, 0, sizeof(*bus));
  return 0;
}

int raspi4b_pwm_bus_close(struct raspi4b_pwm_bus_s *bus)
{
  return close_bus(bus, false);
}

int raspi4b_pwm_bus_recover_close(struct raspi4b_pwm_bus_s *bus)
{
  return close_bus(bus, true);
}

int raspi4b_pwm_bus_apply(struct raspi4b_pwm_bus_s *bus,
                          const struct bcm2711_pwm_config_s *config)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus))
    {
      return -ENODEV;
    }
  if (bus->fault)
    {
      return -EUCLEAN;
    }
  if (!bus->ready)
    {
      return -ENODEV;
    }
  if (config == NULL || wraps(config, sizeof(*config)) ||
      overlaps(config, sizeof(*config), bus, sizeof(*bus)))
    {
      return -EINVAL;
    }
  for (unsigned int i = 0; i < RASPI4B_PWM_CHANNELS; i++)
    {
      if (config->channel[i].enabled &&
          !(bus->resources.channel_mask & (1u << i)))
        {
          return -ENODEV;
        }
    }
  /* Never program/enable an output after an external mux/pull change. The
   * read-only group check retains a pin FAULT on contradiction; only an
   * explicit recover_close may restore and relinquish the lease.
   */
  int ret = normal(bcm2711_pinctrl_check(&bus->pins));
  if (ret < 0)
    {
      if (ret == -EUCLEAN)
        {
          bus->fault = true;
        }
      return ret;
    }
  ret = bcm2711_pwm_apply(&bus->core, config);
  if (bus->core.fault)
    {
      bus->fault = true;
    }
  return ret;
}

int raspi4b_pwm_bus_restore(struct raspi4b_pwm_bus_s *bus)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus))
    {
      return -ENODEV;
    }
  if (!bus->ready)
    {
      return -ENODEV;
    }
  int ret = bcm2711_pwm_restore(&bus->core);
  if (bus->core.fault)
    {
      bus->fault = true;
    }
  return ret;
}

static int initialize(struct raspi4b_pwm_bus_s *bus,
                       const struct raspi4b_pwm_bus_config_s *c, bool ceiling)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (bus == NULL || c == NULL || wraps(c, sizeof(*c)) ||
      overlaps(c, sizeof(*c), bus, sizeof(*bus)))
    {
      return -EINVAL;
    }
  if (bus->identity != NULL)
    {
      return -EBUSY;
    }
  if (c->platform.acquire == NULL || c->platform.release == NULL ||
      c->pinctrl == NULL || c->pinctrl->gpio == NULL ||
      c->pinctrl->gpio->pinctrl != c->pinctrl || c->io.read == NULL ||
      c->io.write == NULL || c->io.barrier == NULL)
    {
      return -EINVAL;
    }
  struct raspi4b_pwm_resources_s r;
  int ret = raspi4b_pwm_resources(c->fdt, c->fdt_size, c->instance, &r);
  if (ret != 0)
    {
      return ret;
    }
  if (c->mmio_base != r.base || c->mmio_size != r.size ||
      (uintptr_t)c->pinctrl->gpio->base != r.gpio_base ||
      c->pinctrl->gpio->size < r.gpio_size ||
      c->pinctrl->gpio->size < BCM2711_PINCTRL_SIZE)
    {
      return -EINVAL;
    }
  struct bcm2711_pin_config_s original[RASPI4B_PWM_CHANNELS];
  struct bcm2711_pin_config_s desired[RASPI4B_PWM_CHANNELS];
  unsigned int count = 0;
  for (unsigned int channel = 0; channel < RASPI4B_PWM_CHANNELS; channel++)
    {
      if (!(r.channel_mask & (1u << channel)))
        {
          continue;
        }
      const struct bcm2711_pin_config_s *pin = &c->original[channel];
      if (pin->pin != r.pins[channel].pin || pin->state.function > 7 ||
          pin->state.pull > BCM2711_PIN_PULL_DOWN ||
          (pin->state.function == BCM2711_PIN_OUTPUT &&
           !pin->state.latch_known))
        {
          return -EINVAL;
        }
      original[count] = *pin;
      desired[count] = *pin;
      desired[count].state.function = r.pins[channel].function;
      if (r.pins[channel].pull_present)
        {
          desired[count].state.pull = r.pins[channel].pull;
        }
      count++;
    }

  bus->identity = bus;
  bus->resources = r;
  bus->io = c->io;
  bus->platform = c->platform;
  bus->parent_is_ceiling = ceiling;
  bus->platform_started = true;
  ret = normal(bus->platform.acquire(bus->platform.context, &bus->resources,
                                      &bus->parent_hz));
  if (ret == 0 && !bus->parent_hz)
    {
      ret = -ERANGE;
    }
  struct bcm2711_pwm_ops_s core =
    {.read = io_read, .write = io_write, .barrier = io_barrier,
     .context = bus};
  if (ret == 0)
    {
      ret = ceiling ?
        bcm2711_pwm_initialize_ceiling(&bus->core, &core, bus->parent_hz) :
        bcm2711_pwm_initialize(&bus->core, &core, bus->parent_hz);
    }
  if (ret == 0)
    {
      ret = normal(bcm2711_pinctrl_acquire(c->pinctrl, &bus->pins,
                                           original, count));
    }
  if (ret == 0)
    {
      ret = normal(bcm2711_pinctrl_apply(&bus->pins, desired, count));
    }
  if (ret == 0)
    {
      bus->ready = true;
      return 0;
    }

  bus->error = ret;
  int cleanup = close_resources(bus, false);
  if (cleanup < 0)
    {
      bus->cleanup_error = cleanup;
      bus->fault = true;
      return -EUCLEAN;
    }
  memset(bus, 0, sizeof(*bus));
  return ret;
}

int raspi4b_pwm_bus_initialize(struct raspi4b_pwm_bus_s *bus,
                               const struct raspi4b_pwm_bus_config_s *c)
{
  return initialize(bus, c, false);
}

int raspi4b_pwm_bus_initialize_ceiling(
                               struct raspi4b_pwm_bus_s *bus,
                               const struct raspi4b_pwm_bus_config_s *c)
{
  return initialize(bus, c, true);
}
