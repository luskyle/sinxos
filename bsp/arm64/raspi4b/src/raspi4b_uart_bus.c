/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_bus.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_uart_bus.h"

static int normal(int ret) { return ret > 0 ? -EIO : ret; }

static bool valid(struct raspi4b_uart_bus_s *bus)
{
  return bus != NULL && bus->identity == bus;
}

static bool wraps(const void *p, size_t size)
{
  return p != NULL && (uintptr_t)p > UINTPTR_MAX - size;
}

static bool overlaps(const void *a, size_t asize,
                     const void *b, size_t bsize)
{
  return a != NULL && b != NULL && asize != 0 && bsize != 0 &&
         (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static bool faulted(const struct raspi4b_uart_bus_s *bus)
{
  return bus->fault || bus->uart.fault || bus->pins.fault;
}

static int io_read(void *context, unsigned int offset, uint32_t *value)
{
  struct raspi4b_uart_bus_s *bus = context;
  return bus->io.read(bus->io.context, offset, value);
}

static int io_write(void *context, unsigned int offset, uint32_t value)
{
  struct raspi4b_uart_bus_s *bus = context;
  return bus->io.write(bus->io.context, offset, value);
}

static void io_barrier(void *context)
{
  struct raspi4b_uart_bus_s *bus = context;
  bus->io.barrier(bus->io.context);
}

static uint64_t io_now_us(void *context)
{
  struct raspi4b_uart_bus_s *bus = context;
  return bus->io.now_us(bus->io.context);
}

static void io_relax(void *context)
{
  struct raspi4b_uart_bus_s *bus = context;
  bus->io.relax(bus->io.context);
}

static int check_pins(struct raspi4b_uart_bus_s *bus)
{
  int ret = normal(bcm2711_pinctrl_check(&bus->pins));
  if (ret < 0)
    {
      bus->fault = true;
    }
  return ret;
}

static int core_result(struct raspi4b_uart_bus_s *bus, int ret)
{
  ret = normal(ret);
  if (ret < 0 && bus->uart.fault)
    {
      bus->fault = true;
    }
  return ret;
}

static int close_resources(struct raspi4b_uart_bus_s *bus, bool recover)
{
  int ret;
  bus->ready = false;
  if (bus->uart.identity != NULL)
    {
      if (bus->uart.fault)
        {
          if (!recover)
            {
              return -EUCLEAN;
            }
          ret = normal(pl011_uart_recover(&bus->uart));
          if (ret < 0)
            {
              return ret;
            }
        }
      else
        {
          ret = normal(pl011_uart_restore(&bus->uart));
          if (ret < 0)
            {
              return ret;
            }
        }
      ret = normal(pl011_uart_uninitialize(&bus->uart));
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
      ret = normal(bus->platform.release(bus->platform.context,
                                         &bus->resources));
      if (ret < 0)
        {
          return ret;
        }
      bus->platform_started = false;
    }
  return 0;
}

static int close_bus(struct raspi4b_uart_bus_s *bus, bool recover)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus))
    {
      return -ENODEV;
    }
  if (faulted(bus) && !recover)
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

int raspi4b_uart_bus_close(struct raspi4b_uart_bus_s *bus)
{
  return close_bus(bus, false);
}

int raspi4b_uart_bus_recover_close(struct raspi4b_uart_bus_s *bus)
{
  if (valid(bus) && !faulted(bus))
    {
      return -EINVAL;
    }
  return close_bus(bus, true);
}

int raspi4b_uart_bus_initialize(struct raspi4b_uart_bus_s *bus,
                                const struct raspi4b_uart_bus_config_s *config)
{
  struct raspi4b_uart_resources_s resources;
  struct bcm2711_pin_config_s desired[RASPI4B_UART_MAX_PINS];
  struct pl011_uart_ops_s ops;
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (bus == NULL || config == NULL || wraps(config, sizeof(*config)) ||
      overlaps(config, sizeof(*config), bus, sizeof(*bus)) ||
      config->fdt == NULL || config->fdt_size == 0 ||
      config->uart < 2u || config->uart > 5u ||
      config->mmio_base == 0 || config->mmio_size == 0 ||
      config->pinctrl == NULL || config->pinctrl->gpio == NULL ||
      config->pinctrl->gpio->pinctrl != config->pinctrl ||
      config->io.read == NULL || config->io.write == NULL ||
      config->io.barrier == NULL || config->io.now_us == NULL ||
      config->io.relax == NULL || config->platform.acquire == NULL ||
      config->platform.release == NULL)
    {
      return -EINVAL;
    }
  if (bus->identity != NULL)
    {
      return -EBUSY;
    }

  ret = raspi4b_uart_resources(config->fdt, config->fdt_size,
                              config->uart, &resources);
  if (ret < 0)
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
  for (unsigned int i = 0; i < resources.pin_count; i++)
    {
      const struct bcm2711_pin_config_s *original = &config->original[i];
      if (original->pin != resources.pins[i].pin ||
          original->state.function > 7u ||
          original->state.pull > BCM2711_PIN_PULL_DOWN ||
          (original->state.function == BCM2711_PIN_OUTPUT &&
           !original->state.latch_known))
        {
          return -EINVAL;
        }
      desired[i] = *original;
      desired[i].state.function = resources.pins[i].function;
      if (resources.pins[i].pull_present)
        {
          desired[i].state.pull = resources.pins[i].pull;
        }
    }

  bus->identity = bus;
  bus->resources = resources;
  bus->io = config->io;
  bus->platform = config->platform;
  bus->platform_started = true;
  ret = normal(bus->platform.acquire(bus->platform.context, &bus->resources,
                                     &bus->uart_clock_hz));
  if (ret == 0 && bus->uart_clock_hz == 0)
    {
      ret = -ERANGE;
    }
  ops = (struct pl011_uart_ops_s)
    {
      io_read, io_write, io_barrier, io_now_us, io_relax, bus
    };
  if (ret == 0)
    {
      ret = normal(pl011_uart_initialize(&bus->uart, &ops,
                                         bus->uart_clock_hz));
    }
  if (ret == 0)
    {
      ret = normal(bcm2711_pinctrl_acquire(config->pinctrl, &bus->pins,
                                           config->original,
                                           resources.pin_count));
    }
  if (ret == 0)
    {
      ret = normal(bcm2711_pinctrl_apply(&bus->pins, desired,
                                         resources.pin_count));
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

int raspi4b_uart_bus_configure_format(
  struct raspi4b_uart_bus_s *bus, uint32_t baud_hz, bool flow_control,
  const struct pl011_uart_format_s *format)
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
  if (bus->fault || bus->uart.fault)
    {
      return -EUCLEAN;
    }
  if (baud_hz == 0 ||
      (flow_control && !bus->resources.flow_control))
    {
      return baud_hz == 0 ? -EINVAL : -ENOTSUP;
    }
  int ret = check_pins(bus);
  if (ret == 0)
    {
      ret = core_result(bus, pl011_uart_configure_format(
                              &bus->uart, baud_hz, flow_control, format));
    }
  return ret;
}

int raspi4b_uart_bus_configure(struct raspi4b_uart_bus_s *bus,
                               uint32_t baud_hz, bool flow_control)
{
  static const struct pl011_uart_format_s format8n1 =
    { 8u, false, false, false, false };
  return raspi4b_uart_bus_configure_format(bus, baud_hz, flow_control,
                                           &format8n1);
}

int raspi4b_uart_bus_write(struct raspi4b_uart_bus_s *bus,
                           const uint8_t *bytes, size_t count,
                           unsigned int timeout_us)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus) || !bus->ready)
    {
      return -ENODEV;
    }
  if (bus->fault || bus->uart.fault)
    {
      return -EUCLEAN;
    }
  if (bytes == NULL || count == 0 || timeout_us == 0 ||
      timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  int ret = check_pins(bus);
  if (ret == 0)
    {
      ret = core_result(bus, pl011_uart_write(&bus->uart, bytes, count,
                                              timeout_us));
    }
  return ret;
}

int raspi4b_uart_bus_tx_ready(struct raspi4b_uart_bus_s *bus)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus) || !bus->ready)
    {
      return -ENODEV;
    }
  if (bus->fault || bus->uart.fault)
    {
      return -EUCLEAN;
    }
  int ret = check_pins(bus);
  if (ret == 0)
    {
      ret = pl011_uart_tx_ready(&bus->uart);
      if (ret < 0)
        {
          ret = normal(ret);
          if (bus->uart.fault)
            {
              bus->fault = true;
            }
        }
    }
  return ret;
}

int raspi4b_uart_bus_write_byte(struct raspi4b_uart_bus_s *bus, uint8_t byte)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus) || !bus->ready)
    {
      return -ENODEV;
    }
  if (bus->fault || bus->uart.fault)
    {
      return -EUCLEAN;
    }
  int ret = check_pins(bus);
  if (ret == 0)
    {
      ret = core_result(bus, pl011_uart_write_byte(&bus->uart, byte));
    }
  return ret;
}

int raspi4b_uart_bus_read(struct raspi4b_uart_bus_s *bus, uint8_t *bytes,
                          size_t count, unsigned int timeout_us)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus) || !bus->ready)
    {
      return -ENODEV;
    }
  if (bus->fault || bus->uart.fault)
    {
      return -EUCLEAN;
    }
  if (bytes == NULL || count == 0 || timeout_us == 0 ||
      timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  int ret = check_pins(bus);
  if (ret == 0)
    {
      ret = core_result(bus, pl011_uart_read(&bus->uart, bytes, count,
                                             timeout_us));
    }
  return ret;
}

int raspi4b_uart_bus_flush(struct raspi4b_uart_bus_s *bus,
                           unsigned int timeout_us)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus) || !bus->ready)
    {
      return -ENODEV;
    }
  if (bus->fault || bus->uart.fault)
    {
      return -EUCLEAN;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  int ret = check_pins(bus);
  if (ret == 0)
    {
      ret = core_result(bus, pl011_uart_flush(&bus->uart, timeout_us));
    }
  return ret;
}

int raspi4b_uart_bus_set_break(struct raspi4b_uart_bus_s *bus, bool enable)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus) || !bus->ready)
    {
      return -ENODEV;
    }
  if (bus->fault || bus->uart.fault)
    {
      return -EUCLEAN;
    }
  int ret = check_pins(bus);
  if (ret == 0)
    {
      ret = core_result(bus, pl011_uart_set_break(&bus->uart, enable));
    }
  return ret;
}

int raspi4b_uart_bus_modem_status(
  struct raspi4b_uart_bus_s *bus, struct pl011_uart_modem_s *modem)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus) || !bus->ready)
    {
      return -ENODEV;
    }
  if (bus->fault || bus->uart.fault)
    {
      return -EUCLEAN;
    }
  if (modem == NULL)
    {
      return -EINVAL;
    }
  if (!bus->resources.flow_control)
    {
      return -ENOTSUP;
    }
  int ret = check_pins(bus);
  if (ret == 0)
    {
      ret = core_result(bus, pl011_uart_modem_status(&bus->uart, modem));
    }
  return ret;
}

int raspi4b_uart_bus_set_rts(struct raspi4b_uart_bus_s *bus, bool asserted)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus) || !bus->ready)
    {
      return -ENODEV;
    }
  if (bus->fault || bus->uart.fault)
    {
      return -EUCLEAN;
    }
  if (!bus->resources.flow_control)
    {
      return -ENOTSUP;
    }
  int ret = check_pins(bus);
  if (ret == 0)
    {
      ret = core_result(bus, pl011_uart_set_rts(&bus->uart, asserted));
    }
  return ret;
}

int raspi4b_uart_bus_stop(struct raspi4b_uart_bus_s *bus)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus) || !bus->ready)
    {
      return -ENODEV;
    }
  return core_result(bus, pl011_uart_stop(&bus->uart));
}

int raspi4b_uart_bus_restore(struct raspi4b_uart_bus_s *bus)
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
  if (bus->fault || bus->uart.fault)
    {
      return -EUCLEAN;
    }
  int ret = check_pins(bus);
  if (ret == 0)
    {
      ret = core_result(bus, pl011_uart_restore(&bus->uart));
    }
  return ret;
}

int raspi4b_uart_bus_recover(struct raspi4b_uart_bus_s *bus)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus) || !bus->ready)
    {
      return -ENODEV;
    }
  int ret = check_pins(bus);
  if (ret == 0)
    {
      ret = normal(pl011_uart_recover(&bus->uart));
    }
  if (ret < 0)
    {
      bus->fault = true;
      return ret;
    }
  bus->fault = false;
  return 0;
}
