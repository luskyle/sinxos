/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_bus.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_bt_bus.h"

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static bool valid(struct raspi4b_bt_bus_s *bus)
{
  return bus != NULL && bus->identity == bus;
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

static int io_read(void *context, unsigned int offset, uint32_t *value)
{
  struct raspi4b_bt_bus_s *bus = context;
  return bus->io.read(bus->io.context, offset, value);
}

static int io_write(void *context, unsigned int offset, uint32_t value)
{
  struct raspi4b_bt_bus_s *bus = context;
  return bus->io.write(bus->io.context, offset, value);
}

static void io_barrier(void *context)
{
  struct raspi4b_bt_bus_s *bus = context;
  bus->io.barrier(bus->io.context);
}

static uint64_t io_now(void *context)
{
  struct raspi4b_bt_bus_s *bus = context;
  return bus->io.now_us(bus->io.context);
}

static void io_relax(void *context)
{
  struct raspi4b_bt_bus_s *bus = context;
  bus->io.relax(bus->io.context);
}

static int resource_pin(const struct raspi4b_bt_resources_s *resources,
                        unsigned int pin)
{
  unsigned int i;
  for (i = 0; i < 4; i++)
    {
      if (resources->pins[i].pin == pin)
        {
          return (int)i;
        }
    }
  return -1;
}

static int validate_pins(const struct raspi4b_bt_resources_s *resources,
                         const struct raspi4b_bt_bus_config_s *config,
                         struct bcm2711_pin_config_s *original,
                         struct bcm2711_pin_config_s *desired)
{
  unsigned int count = 0;
  unsigned int i;
  for (i = 0; i < RASPI4B_BT_CONSOLE_PINS; i++)
    {
      const struct bcm2711_pin_config_s *pin =
        &config->original_console[i];
      if (pin->pin != 14u + i ||
          pin->state.function != BCM2711_PIN_ALT0 ||
          pin->state.pull > BCM2711_PIN_PULL_DOWN)
        {
          return -EINVAL;
        }
      original[count] = *pin;
      desired[count++] = *pin;
    }
  for (i = 0; i < RASPI4B_BT_PINS; i++)
    {
      unsigned int pin_number = 30u + i;
      const struct bcm2711_pin_config_s *pin = &config->original_bt[i];
      int index = resource_pin(resources, pin_number);
      if (index < 0 || pin->pin != pin_number ||
          pin->state.function > 7u ||
          pin->state.pull > BCM2711_PIN_PULL_DOWN ||
          (pin->state.function == BCM2711_PIN_OUTPUT &&
           !pin->state.latch_known))
        {
          return -EINVAL;
        }
      original[count] = *pin;
      desired[count] = *pin;
      desired[count].state.function = BCM2711_PIN_ALT5;
      if (resources->pins[index].pull_present)
        {
          desired[count].state.pull = resources->pins[index].pull;
        }
      count++;
    }
  return count == RASPI4B_BT_LEASE_PINS ? 0 : -EINVAL;
}

static int close_resources(struct raspi4b_bt_bus_s *bus, bool recover)
{
  int ret;
  bus->ready = false;
  if (bus->receive.stop != NULL)
    {
      ret = recover && bus->receive.recover != NULL ?
        bus->receive.recover(bus->receive.context) :
        bus->receive.stop(bus->receive.context);
      if (ret < 0)
        {
          bus->cleanup_error = ret;
          bus->fault = true;
          return ret;
        }
      bus->receive.stop = NULL;
    }
  if (bus->core.identity != NULL)
    {
      if (bus->core.fault)
        {
          if (!recover)
            {
              return -EUCLEAN;
            }
          ret = normal(bcm2835_aux_uart_recover(&bus->core));
          if (ret < 0)
            {
              return ret;
            }
        }
      ret = normal(bcm2835_aux_uart_restore(&bus->core));
      if (ret == 0)
        {
          ret = normal(bcm2835_aux_uart_uninitialize(&bus->core));
        }
      if (ret < 0)
        {
          return ret;
        }
    }
  if (bus->power_attempted)
    {
      ret = normal(bus->platform.power_off(bus->platform.context));
      if (ret < 0)
        {
          return ret;
        }
      bus->power_attempted = false;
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

static int close_bus(struct raspi4b_bt_bus_s *bus, bool recover)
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

int raspi4b_bt_bus_close(struct raspi4b_bt_bus_s *bus)
{
  return close_bus(bus, false);
}

int raspi4b_bt_bus_recover_close(struct raspi4b_bt_bus_s *bus)
{
  return close_bus(bus, true);
}

static int buffer_check(struct raspi4b_bt_bus_s *bus, const void *bytes,
                        size_t count, unsigned int timeout_us)
{
  if (bytes == NULL || count == 0 || timeout_us == 0 ||
      timeout_us > 1000000u || wraps(bytes, count) ||
      overlaps(bytes, count, bus, sizeof(*bus)))
    {
      return -EINVAL;
    }
  return 0;
}

int raspi4b_bt_bus_write(struct raspi4b_bt_bus_s *bus,
                         const uint8_t *bytes, size_t count,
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
  if (bus->fault)
    {
      return -EUCLEAN;
    }
  if (!bus->ready)
    {
      return -ENODEV;
    }
  int ret = buffer_check(bus, bytes, count, timeout_us);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2835_aux_uart_write(&bus->core, bytes, count, timeout_us);
  if (bus->core.fault)
    {
      bus->fault = true;
    }
  return ret;
}

int raspi4b_bt_bus_read(struct raspi4b_bt_bus_s *bus,
                        uint8_t *bytes, size_t count,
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
  if (bus->fault)
    {
      return -EUCLEAN;
    }
  if (!bus->ready)
    {
      return -ENODEV;
    }
  int ret = buffer_check(bus, bytes, count, timeout_us);
  if (ret < 0)
    {
      return ret;
    }
  if (bus->receive.read != NULL)
    {
      ret = bus->receive.read(bus->receive.context, bytes, count,
                              timeout_us);
      if (ret < 0)
        {
          memset(bytes, 0, count);
        }
      return ret;
    }
  ret = bcm2835_aux_uart_read(&bus->core, bytes, count, timeout_us);
  if (bus->core.fault)
    {
      bus->fault = true;
    }
  return ret;
}

int raspi4b_bt_bus_initialize(struct raspi4b_bt_bus_s *bus,
                              const struct raspi4b_bt_bus_config_s *config)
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
      config->platform.power_on == NULL ||
      config->platform.power_off == NULL ||
      config->platform.release == NULL || config->pinctrl == NULL ||
      config->pinctrl->gpio == NULL ||
      config->pinctrl->gpio->pinctrl != config->pinctrl ||
      config->io.read == NULL || config->io.write == NULL ||
      config->io.barrier == NULL || config->io.now_us == NULL ||
      config->io.relax == NULL)
    {
      return -EINVAL;
    }
  if ((config->receive.initialize == NULL) !=
      (config->receive.start == NULL) ||
      (config->receive.initialize == NULL) !=
      (config->receive.read == NULL) ||
      (config->receive.initialize == NULL) !=
      (config->receive.stop == NULL) ||
      (config->receive.initialize == NULL) !=
      (config->receive.recover == NULL))
    {
      return -EINVAL;
    }

  struct raspi4b_bt_resources_s resources;
  int ret = raspi4b_bt_resources(config->fdt, config->fdt_size, &resources);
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

  struct bcm2711_pin_config_s original[RASPI4B_BT_LEASE_PINS];
  struct bcm2711_pin_config_s desired[RASPI4B_BT_LEASE_PINS];
  ret = validate_pins(&resources, config, original, desired);
  if (ret < 0)
    {
      return ret;
    }

  bus->identity = bus;
  bus->resources = resources;
  bus->io = config->io;
  bus->platform = config->platform;
  bus->platform_started = true; /* Includes partial acquisition failures. */
  ret = normal(bus->platform.acquire(bus->platform.context, &bus->resources,
                                      &bus->aux_clock_hz));
  if (ret == 0 && bus->aux_clock_hz == 0)
    {
      ret = -ERANGE;
    }

  struct bcm2835_aux_uart_ops_s uart_ops =
  {
    .read = io_read,
    .write = io_write,
    .barrier = io_barrier,
    .now_us = io_now,
    .relax = io_relax,
    .context = bus
  };
  if (ret == 0)
    {
      ret = normal(bcm2835_aux_uart_initialize(&bus->core, &uart_ops,
                                                bus->aux_clock_hz));
    }
  if (ret == 0)
    {
      ret = normal(bcm2711_pinctrl_acquire(config->pinctrl, &bus->pins,
                                           original,
                                           RASPI4B_BT_LEASE_PINS));
    }
  if (ret == 0)
    {
      ret = normal(bcm2711_pinctrl_apply(&bus->pins, desired,
                                         RASPI4B_BT_LEASE_PINS));
    }
  if (ret == 0)
    {
      ret = normal(bcm2835_aux_uart_configure(&bus->core,
                                               resources.max_speed, true));
    }
  if (ret == 0)
    {
      bus->receive = config->receive;
      if (bus->receive.initialize != NULL)
        {
          ret = bus->receive.initialize(bus->receive.context, &bus->core);
        }
    }
  if (ret == 0)
    {
      bus->power_attempted = true;
      ret = normal(bus->platform.power_on(bus->platform.context));
    }
  if (ret == 0 && bus->receive.start != NULL)
    {
      ret = bus->receive.start(bus->receive.context);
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
