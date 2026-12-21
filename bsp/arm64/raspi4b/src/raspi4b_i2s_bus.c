/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_bus.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_i2s_bus.h"

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static bool valid(struct raspi4b_i2s_bus_s *bus)
{
  return bus != NULL && bus->identity == bus;
}

static bool wraps(const void *pointer, size_t size)
{
  return (uintptr_t)pointer > UINTPTR_MAX - size;
}

static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static int io_read(void *context, unsigned int offset, uint32_t *value)
{
  struct raspi4b_i2s_bus_s *bus = context;
  return bus->io.read(bus->io.context, offset, value);
}

static int io_write(void *context, unsigned int offset, uint32_t value)
{
  struct raspi4b_i2s_bus_s *bus = context;
  return bus->io.write(bus->io.context, offset, value);
}

static void io_barrier(void *context)
{
  struct raspi4b_i2s_bus_s *bus = context;
  bus->io.barrier(bus->io.context);
}

static uint64_t io_now_us(void *context)
{
  struct raspi4b_i2s_bus_s *bus = context;
  return bus->io.now_us(bus->io.context);
}

static void io_relax(void *context)
{
  struct raspi4b_i2s_bus_s *bus = context;
  bus->io.relax(bus->io.context);
}

/* A core recovery only disarms and clears FAULT; restore is still required to
 * return all original registers before the controller may be uninitialized.
 */
static int close_resources(struct raspi4b_i2s_bus_s *bus, bool recover)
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
          ret = normal(bcm2835_i2s_recover(&bus->core));
          if (ret < 0)
            {
              return ret;
            }
        }
      ret = normal(bcm2835_i2s_stop(&bus->core));
      if (ret == 0)
        {
          ret = normal(bcm2835_i2s_restore(&bus->core));
        }
      if (ret == 0)
        {
          ret = normal(bcm2835_i2s_uninitialize(&bus->core));
        }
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

static int close_bus(struct raspi4b_i2s_bus_s *bus, bool recover)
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

int raspi4b_i2s_bus_close(struct raspi4b_i2s_bus_s *bus)
{
  return close_bus(bus, false);
}

int raspi4b_i2s_bus_recover_close(struct raspi4b_i2s_bus_s *bus)
{
  return close_bus(bus, true);
}

int raspi4b_i2s_bus_apply(struct raspi4b_i2s_bus_s *bus,
                          const struct bcm2835_i2s_config_s *config)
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
  uint32_t bit_clock;
  int ret = bcm2835_i2s_bit_clock(config, &bit_clock);
  if (ret < 0)
    {
      return ret;
    }
  if ((config->direction == BCM2835_I2S_TX &&
       !bus->resources.tx_supported) ||
      (config->direction == BCM2835_I2S_RX &&
       !bus->resources.rx_supported))
    {
      return -ENODEV;
    }
  if (bus->core.active || bus->core.programmed)
    {
      return -EBUSY;
    }
  if (bus->core.fault)
    {
      bus->fault = true;
      return -EUCLEAN;
    }

  ret = normal(bcm2711_pinctrl_check(&bus->pins));
  if (ret < 0)
    {
      if (ret == -EUCLEAN)
        {
          bus->fault = true;
        }
      return ret;
    }

  if (bit_clock != bus->bit_clock_hz)
    {
      uint32_t actual = 0;
      ret = normal(bus->platform.set_rate(bus->platform.context,
                                          bit_clock, &actual));
      if (ret == 0 && actual != bit_clock)
        {
          ret = -ERANGE;
        }
      if (ret < 0)
        {
          bus->fault = true;
          return ret;
        }
      bus->bit_clock_hz = bit_clock;
    }

  ret = bcm2835_i2s_apply(&bus->core, config);
  if (bus->core.fault)
    {
      bus->fault = true;
    }
  return ret;
}

static int transfer_checks(struct raspi4b_i2s_bus_s *bus, bool rx,
                           const uint32_t *words, size_t count,
                           unsigned int timeout_us)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus))
    {
      return -ENODEV;
    }
  if (bus->fault || bus->core.fault)
    {
      bus->fault = true;
      return -EUCLEAN;
    }
  if (!bus->ready)
    {
      return -ENODEV;
    }
  if (!bus->core.active ||
      bus->core.config.direction !=
      (rx ? BCM2835_I2S_RX : BCM2835_I2S_TX) || words == NULL ||
      count == 0 || count > SIZE_MAX / sizeof(*words) ||
      timeout_us == 0 || timeout_us > 1000000)
    {
      return -EINVAL;
    }
  size_t bytes = count * sizeof(*words);
  if (wraps(words, bytes) || overlaps(words, bytes, bus, sizeof(*bus)))
    {
      return -EINVAL;
    }
  int ret = normal(bcm2711_pinctrl_check(&bus->pins));
  if (ret < 0)
    {
      if (ret == -EUCLEAN)
        {
          bus->fault = true;
        }
      return ret;
    }
  return 0;
}

int raspi4b_i2s_bus_snapshot_pins(
  struct bcm2711_pinctrl_s *pinctrl,
  const struct raspi4b_i2s_resources_s *resources,
  struct bcm2711_pin_config_s original[4])
{
  if (pinctrl == NULL || resources == NULL || original == NULL ||
      resources->signal_mask == 0 ||
      (resources->signal_mask & ~RASPI4B_I2S_SIGNAL_ALL) != 0)
    {
      return -EINVAL;
    }
  struct bcm2711_pin_config_s snapshot[4];
  memset(snapshot, 0, sizeof(snapshot));
  for (unsigned int role = 0; role < 4; role++)
    {
      if (!(resources->signal_mask & (1u << role)))
        {
          continue;
        }
      snapshot[role].pin = resources->pins[role].pin;
      int ret = bcm2711_pinctrl_read(pinctrl, snapshot[role].pin,
                                     &snapshot[role].state);
      if (ret < 0)
        {
          return ret;
        }
    }
  memcpy(original, snapshot, sizeof(snapshot));
  return 0;
}

int raspi4b_i2s_bus_write(struct raspi4b_i2s_bus_s *bus,
                          const uint32_t *words, size_t count,
                          unsigned int timeout_us)
{
  int ret = transfer_checks(bus, false, words, count, timeout_us);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2835_i2s_write(&bus->core, words, count, timeout_us);
  if (bus->core.fault)
    {
      bus->fault = true;
    }
  return ret;
}

int raspi4b_i2s_bus_read(struct raspi4b_i2s_bus_s *bus, uint32_t *words,
                         size_t count, unsigned int timeout_us)
{
  int ret = transfer_checks(bus, true, words, count, timeout_us);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2835_i2s_read(&bus->core, words, count, timeout_us);
  if (bus->core.fault)
    {
      bus->fault = true;
    }
  return ret;
}

int raspi4b_i2s_bus_restore(struct raspi4b_i2s_bus_s *bus)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus))
    {
      return -ENODEV;
    }
  if (bus->fault || bus->core.fault)
    {
      bus->fault = true;
      return -EUCLEAN;
    }
  if (!bus->ready)
    {
      return -ENODEV;
    }
  int ret = normal(bcm2835_i2s_stop(&bus->core));
  if (ret == 0)
    {
      ret = normal(bcm2835_i2s_restore(&bus->core));
    }
  if (bus->core.fault)
    {
      bus->fault = true;
    }
  return ret;
}

static int initialize(struct raspi4b_i2s_bus_s *bus,
                      const struct raspi4b_i2s_bus_config_s *config)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (bus == NULL || config == NULL || wraps(config, sizeof(*config)) ||
      overlaps(config, sizeof(*config), bus, sizeof(*bus)))
    {
      return -EINVAL;
    }
  if (bus->identity != NULL)
    {
      return -EBUSY;
    }
  if (config->platform.acquire == NULL ||
      config->platform.set_rate == NULL ||
      config->platform.release == NULL || config->pinctrl == NULL ||
      config->pinctrl->gpio == NULL ||
      config->pinctrl->gpio->pinctrl != config->pinctrl ||
      config->io.read == NULL || config->io.write == NULL ||
      config->io.barrier == NULL || config->io.now_us == NULL ||
      config->io.relax == NULL)
    {
      return -EINVAL;
    }

  struct raspi4b_i2s_resources_s resources;
  int ret = raspi4b_i2s_resources(config->fdt, config->fdt_size,
                                  &resources);
  if (ret != 0)
    {
      return ret;
    }
  if (config->mmio_base != resources.base ||
      config->mmio_size != resources.size ||
      (uintptr_t)config->pinctrl->gpio->base != resources.gpio_base ||
      config->pinctrl->gpio->size < resources.gpio_size ||
      config->pinctrl->gpio->size < BCM2711_PINCTRL_SIZE)
    {
      return -EINVAL;
    }

  struct bcm2711_pin_config_s original[4];
  struct bcm2711_pin_config_s desired[4];
  unsigned int count = 0;
  for (unsigned int role = 0; role < 4; role++)
    {
      if (!(resources.signal_mask & (1u << role)))
        {
          continue;
        }
      const struct bcm2711_pin_config_s *pin = &config->original[role];
      if (pin->pin != resources.pins[role].pin ||
          pin->state.function > 7 ||
          pin->state.pull > BCM2711_PIN_PULL_DOWN ||
          (pin->state.function == BCM2711_PIN_OUTPUT &&
           !pin->state.latch_known))
        {
          return -EINVAL;
        }
      original[count] = *pin;
      desired[count] = *pin;
      desired[count].state.function = resources.pins[role].function;
      if (resources.pins[role].pull_present)
        {
          desired[count].state.pull = resources.pins[role].pull;
        }
      count++;
    }

  bus->identity = bus;
  bus->resources = resources;
  bus->io = config->io;
  bus->platform = config->platform;
  bus->platform_started = true;
  ret = normal(bus->platform.acquire(bus->platform.context,
                                      &bus->resources));

  struct bcm2835_i2s_ops_s core =
    {.read = io_read, .write = io_write, .barrier = io_barrier,
     .now_us = io_now_us, .relax = io_relax, .context = bus};
  if (ret == 0)
    {
      ret = normal(bcm2835_i2s_initialize(&bus->core, &core));
    }
  if (ret == 0)
    {
      ret = normal(bcm2711_pinctrl_acquire(config->pinctrl, &bus->pins,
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

int raspi4b_i2s_bus_initialize(struct raspi4b_i2s_bus_s *bus,
                               const struct raspi4b_i2s_bus_config_s *config)
{
  return initialize(bus, config);
}
