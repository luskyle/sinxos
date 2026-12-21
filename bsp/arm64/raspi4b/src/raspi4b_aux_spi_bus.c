/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_spi_bus.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_aux_spi_bus.h"

static int normal(int ret) { return ret > 0 ? -EIO : ret; }
static bool valid(struct raspi4b_aux_spi_bus_s *bus)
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
  struct raspi4b_aux_spi_bus_s *bus = context;
  return bus->io.read(bus->io.context, offset, value);
}

static int io_write(void *context, unsigned int offset, uint32_t value)
{
  struct raspi4b_aux_spi_bus_s *bus = context;
  return bus->io.write(bus->io.context, offset, value);
}

static void io_barrier(void *context)
{
  struct raspi4b_aux_spi_bus_s *bus = context;
  bus->io.barrier(bus->io.context);
}

static uint64_t io_now(void *context)
{
  struct raspi4b_aux_spi_bus_s *bus = context;
  return bus->io.now_us(bus->io.context);
}

static void io_relax(void *context)
{
  struct raspi4b_aux_spi_bus_s *bus = context;
  bus->io.relax(bus->io.context);
}

/* The resource parser requires active-low GPIO CS. Pinctrl publishes the
 * verified line level before the platform timing callback runs, so a failed
 * timing callback leaves a known but potentially unsafe external state and
 * the core's cs_pending/FAULT handling retains ownership.
 */
static int io_select(void *context, unsigned int chip_select, bool asserted)
{
  struct raspi4b_aux_spi_bus_s *bus = context;
  if (!valid(bus) || chip_select >= bus->resources.num_cs ||
      !(bus->resources.chip_select_mask & (1u << chip_select)) ||
      !bus->pins.active)
    {
      return -ENODEV;
    }
  int ret = bcm2711_pinctrl_output(&bus->pins,
                                    bus->resources.cs_gpios[chip_select],
                                    !asserted);
  if (ret < 0)
    {
      return ret;
    }
  return normal(bus->platform.select_timing(bus->platform.context,
                                             chip_select, asserted));
}

static int close_resources(struct raspi4b_aux_spi_bus_s *bus, bool recover)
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
          ret = normal(bcm2711_aux_spi_recover(&bus->core));
          if (ret < 0)
            {
              return ret;
            }
        }
      ret = normal(bcm2711_aux_spi_uninitialize(&bus->core));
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

static int close_bus(struct raspi4b_aux_spi_bus_s *bus, bool recover)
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

int raspi4b_aux_spi_bus_close(struct raspi4b_aux_spi_bus_s *bus)
{
  return close_bus(bus, false);
}

int raspi4b_aux_spi_bus_recover_close(struct raspi4b_aux_spi_bus_s *bus)
{
  return close_bus(bus, true);
}

static int board_aliases(struct raspi4b_aux_spi_bus_s *bus,
                          const struct bcm2711_aux_spi_transfer_s *t,
                          struct bcm2711_aux_spi_result_s *r)
{
  if (t == NULL || r == NULL || wraps(t, sizeof(*t)) || wraps(r, sizeof(*r)) ||
      overlaps(t, sizeof(*t), bus, sizeof(*bus)) ||
      overlaps(r, sizeof(*r), bus, sizeof(*bus)) ||
      overlaps(t, sizeof(*t), r, sizeof(*r)))
    {
      return -EINVAL;
    }
  if (t->chip_select >= RASPI4B_AUX_SPI_MAX_CS ||
      !(bus->resources.device_mask & (1u << t->chip_select)))
    {
      return -ENODEV;
    }
  if (t->mode != bus->resources.devices[t->chip_select].mode)
    {
      return -EINVAL;
    }
  if (t->frequency && (t->frequency >
      bus->resources.devices[t->chip_select].maximum_frequency))
    {
      return -ERANGE;
    }
  if ((t->tx && wraps(t->tx, t->length)) ||
      (t->rx && wraps(t->rx, t->length)))
    {
      return -EOVERFLOW;
    }
  if ((t->tx && overlaps(t->tx, t->length, bus, sizeof(*bus))) ||
      (t->rx && overlaps(t->rx, t->length, bus, sizeof(*bus))))
    {
      return -EINVAL;
    }
  return 0;
}

int raspi4b_aux_spi_bus_transfer(struct raspi4b_aux_spi_bus_s *bus,
             const struct bcm2711_aux_spi_transfer_s *transfer,
             unsigned int timeout_us,
             struct bcm2711_aux_spi_result_s *result)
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
  int ret = board_aliases(bus, transfer, result);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2711_aux_spi_transfer(&bus->core, transfer, timeout_us, result);
  if (bus->core.fault)
    {
      bus->fault = true;
    }
  return ret;
}

static int initialize(struct raspi4b_aux_spi_bus_s *bus,
                       const struct raspi4b_aux_spi_bus_config_s *c,
                       bool ceiling)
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
      c->platform.select_timing == NULL || c->pinctrl == NULL ||
      c->pinctrl->gpio == NULL || c->pinctrl->gpio->pinctrl != c->pinctrl ||
      c->io.read == NULL || c->io.write == NULL || c->io.barrier == NULL ||
      c->io.now_us == NULL || c->io.relax == NULL ||
      c->poll_limit < 32 || c->poll_limit > 10000000)
    {
      return -EINVAL;
    }
  struct raspi4b_aux_spi_resources_s r;
  int ret = raspi4b_aux_spi_resources(c->fdt, c->fdt_size, c->bus, &r);
  if (ret != 0)
    {
      return ret;
    }
  if (c->mmio_base != r.base || c->mmio_size != r.size ||
      (uintptr_t)c->pinctrl->gpio->base != r.gpio_base ||
      c->pinctrl->gpio->size < r.gpio_size ||
      c->pinctrl->gpio->size < BCM2711_PINCTRL_SIZE ||
      c->cs_mask != r.chip_select_mask)
    {
      return -EINVAL;
    }

  struct bcm2711_pin_config_s original[RASPI4B_AUX_SPI_SIGNAL_COUNT +
                                       RASPI4B_AUX_SPI_MAX_CS];
  struct bcm2711_pin_config_s desired[sizeof(original) / sizeof(original[0])];
  unsigned int count = 0;
  for (unsigned int signal = 0; signal < RASPI4B_AUX_SPI_SIGNAL_COUNT;
       signal++)
    {
      const struct bcm2711_pin_config_s *pin = &c->original[signal];
      if (!(r.signal_mask & (1u << signal)) ||
          pin->pin != r.signals[signal].pin || pin->state.function > 7 ||
          pin->state.pull > BCM2711_PIN_PULL_DOWN ||
          (pin->state.function == BCM2711_PIN_OUTPUT &&
           !pin->state.latch_known))
        {
          return -EINVAL;
        }
      original[count] = *pin;
      desired[count] = *pin;
      desired[count].state.function = r.signals[signal].function;
      if (r.signals[signal].pull_present)
        {
          desired[count].state.pull = r.signals[signal].pull;
        }
      count++;
    }
  for (unsigned int cs = 0; cs < RASPI4B_AUX_SPI_MAX_CS; cs++)
    {
      if (!(c->cs_mask & (1u << cs)))
        {
          continue;
        }
      const struct bcm2711_pin_config_s *pin = &c->original_cs[cs];
      if (cs >= r.num_cs || pin->pin != r.cs_gpios[cs] ||
          pin->state.function > 7 ||
          pin->state.pull > BCM2711_PIN_PULL_DOWN ||
          !pin->state.latch_known)
        {
          return -EINVAL;
        }
      original[count] = *pin;
      desired[count] = *pin;
      desired[count].state.function = BCM2711_PIN_OUTPUT;
      desired[count].state.latch_known = true;
      desired[count].state.latch_value = true; /* active-low CS inactive */
      count++;
    }

  bus->identity = bus;
  bus->resources = r;
  bus->io = c->io;
  bus->platform = c->platform;
  bus->parent_is_ceiling = ceiling;
  bus->platform_started = true; /* Includes partial acquisition failures. */
  ret = normal(bus->platform.acquire(bus->platform.context, &bus->resources,
                                      &bus->parent_hz));
  if (ret == 0 && !bus->parent_hz)
    {
      ret = -ERANGE;
    }
  struct bcm2711_aux_spi_config_s core =
  {
    .ops =
    {
      .read = io_read, .write = io_write, .barrier = io_barrier,
      .now_us = io_now, .relax = io_relax, .select = io_select,
      .context = bus
    },
    .parent_hz = bus->parent_hz,
    .chip_select_mask = r.chip_select_mask,
    .poll_limit = c->poll_limit,
    .parent_is_ceiling = ceiling
  };
  if (ret == 0)
    {
      ret = bcm2711_aux_spi_initialize(&bus->core, &core);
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

int raspi4b_aux_spi_bus_initialize(struct raspi4b_aux_spi_bus_s *bus,
                               const struct raspi4b_aux_spi_bus_config_s *c)
{
  return initialize(bus, c, false);
}

int raspi4b_aux_spi_bus_initialize_ceiling(
                               struct raspi4b_aux_spi_bus_s *bus,
                               const struct raspi4b_aux_spi_bus_config_s *c)
{
  return initialize(bus, c, true);
}
