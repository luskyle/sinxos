/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_spi_bus.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "drivers/spi/bcm2711_spi_internal.h"
#include "raspi4b_spi_bus.h"

static int normal(int ret) { return ret > 0 ? -EIO : ret; }
static bool valid(struct raspi4b_spi_bus_s *bus)
{ return bus != NULL && bus->identity == bus; }
static bool wraps(const void *p, size_t size)
{ return (uintptr_t)p > UINTPTR_MAX - size; }
static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

/* The private master protects itself and the caller's descriptors. Protect
 * the encompassing board's pin/platform/resource state from data buffers too.
 * Full sequence/group/capability preflight remains in the actual master.
 */
static int board_aliases(const struct raspi4b_spi_bus_s *bus,
                          const struct spi_sequence_s *s)
{
  if (s == NULL) { return -EINVAL; }
  if (wraps(s, sizeof(*s))) { return -EOVERFLOW; }
  if (overlaps(s, sizeof(*s), bus, sizeof(*bus))) { return -EINVAL; }
  if (!s->ntrans || s->ntrans > BCM2711_SPI_MAX_TRANSFERS || s->trans == NULL)
    { return s->ntrans > BCM2711_SPI_MAX_TRANSFERS ? -E2BIG : -EINVAL; }
  size_t size = s->ntrans * sizeof(*s->trans);
  if (wraps(s->trans, size)) { return -EOVERFLOW; }
  if (overlaps(s->trans, size, bus, sizeof(*bus))) { return -EINVAL; }
  for (unsigned int i = 0; i < s->ntrans; i++)
    {
      const struct spi_trans_s *t = &s->trans[i];
      if ((t->txbuffer && wraps(t->txbuffer, t->nwords)) ||
          (t->rxbuffer && wraps(t->rxbuffer, t->nwords))) { return -EOVERFLOW; }
      if ((t->txbuffer && overlaps(t->txbuffer, t->nwords, bus, sizeof(*bus))) ||
          (t->rxbuffer && overlaps(t->rxbuffer, t->nwords, bus, sizeof(*bus))))
        { return -EINVAL; }
    }
  return 0;
}

int raspi4b_spi_bus_transfer(struct raspi4b_spi_bus_s *bus,
                             const struct spi_sequence_s *sequence)
{
  if (up_interrupt_context()) { return -EPERM; }
  if (!valid(bus)) { return -ENODEV; }
  if (bus->fault) { return -EUCLEAN; }
  if (!bus->ready) { return -ENODEV; }
  int ret = board_aliases(bus, sequence);
  return ret == 0 ? bcm2711_spi_master_transfer(&bus->master, sequence) : ret;
}

static int close_resources(struct raspi4b_spi_bus_s *bus, bool recover)
{
  bus->ready = false;
  int ret;
  if (bus->master.identity != NULL)
    {
      if (bus->master.lock_fault) { return -EUCLEAN; }
      if (bus->master.core.fault)
        {
          if (!recover) { return -EUCLEAN; }
          ret = normal(bcm2711_spi_master_recover(&bus->master));
          if (ret != 0) { return ret; }
        }
      ret = normal(bcm2711_spi_master_uninitialize(&bus->master));
      if (ret != 0) { return ret; }
    }
  /* Never change pins or relinquish the fixed clock/controller before the
   * private master proves the stopped original state and fully detaches.
   */
  if (bus->pins.active)
    {
      if (!recover)
        {
          ret = normal(bcm2711_pinctrl_check(&bus->pins));
          if (ret != 0) { return ret; }
        }
      ret = normal(bcm2711_pinctrl_restore(&bus->pins));
      if (ret == 0) { ret = normal(bcm2711_pinctrl_release(&bus->pins)); }
      if (ret != 0) { return ret; }
    }
  if (bus->platform_started)
    {
      ret = normal(bus->platform.release(bus->platform.context));
      if (ret != 0) { return ret; }
      bus->platform_started = false;
    }
  return 0;
}

static int close_bus(struct raspi4b_spi_bus_s *bus, bool recover)
{
  if (up_interrupt_context()) { return -EPERM; }
  if (!valid(bus)) { return -ENODEV; }
  if (bus->fault && !recover) { return -EUCLEAN; }
  int ret = close_resources(bus, recover);
  if (ret != 0)
    { bus->cleanup_error = ret; bus->fault = true; return -EUCLEAN; }
  memset(bus, 0, sizeof(*bus));
  return 0;
}

int raspi4b_spi_bus_close(struct raspi4b_spi_bus_s *bus)
{ return close_bus(bus, false); }
int raspi4b_spi_bus_recover_close(struct raspi4b_spi_bus_s *bus)
{ return close_bus(bus, true); }

static int initialize(struct raspi4b_spi_bus_s *bus,
                        const struct raspi4b_spi_bus_config_s *c, bool ceiling)
{
  if (up_interrupt_context()) { return -EPERM; }
  if (bus == NULL || c == NULL || wraps(c, sizeof(*c)) ||
      overlaps(c, sizeof(*c), bus, sizeof(*bus))) { return -EINVAL; }
  if (bus->identity != NULL) { return -EBUSY; }
  if (c->platform.acquire == NULL || c->platform.release == NULL ||
      c->pinctrl == NULL || c->pinctrl->gpio == NULL ||
      c->pinctrl->gpio->pinctrl != c->pinctrl ||
      c->io.read == NULL || c->io.write == NULL || c->io.barrier == NULL ||
      c->io.now_us == NULL || c->io.relax == NULL ||
      c->poll_limit < 32 || c->poll_limit > 10000000 ||
      !c->timeout_us || c->timeout_us > 1000000 ||
      !c->mutex_timeout_ms || c->mutex_timeout_ms > 1000) { return -EINVAL; }
  struct raspi4b_spi_resources_s r;
  int ret = raspi4b_spi_resources(c->fdt, c->fdt_size, c->bus, &r);
  if (ret != 0) { return ret; }
  if (c->mmio_base != r.base || c->mmio_size != r.size ||
      (uintptr_t)c->pinctrl->gpio->base != r.gpio_base ||
      c->pinctrl->gpio->size < r.gpio_size ||
      c->pinctrl->gpio->size < BCM2711_PINCTRL_SIZE ||
      c->device_mask != r.device_mask ||
      (r.device_mask == 3 && c->device_id[0] == c->device_id[1]))
    { return -EINVAL; }

  struct bcm2711_pin_config_s original[RASPI4B_SPI_SIGNAL_COUNT];
  struct bcm2711_pin_config_s desired[RASPI4B_SPI_SIGNAL_COUNT];
  unsigned int count = 0;
  for (unsigned int signal = 0; signal < RASPI4B_SPI_SIGNAL_COUNT; signal++)
    {
      if (!(r.signal_mask & (1u << signal))) { continue; }
      const struct bcm2711_pin_config_s *pin = &c->original[signal];
      if (pin->pin != r.signals[signal].pin || pin->state.function > 7 ||
          pin->state.pull > BCM2711_PIN_PULL_DOWN ||
          (pin->state.function == BCM2711_PIN_OUTPUT && !pin->state.latch_known))
        { return -EINVAL; }
      original[count] = *pin;
      desired[count] = *pin;
      desired[count].state.function = r.signals[signal].function;
      if (r.signals[signal].pull_present)
        { desired[count].state.pull = r.signals[signal].pull; }
      count++;
    }
  struct bcm2711_spi_master_config_s master =
    {.ops = c->io, .poll_limit = c->poll_limit,
     .timeout_us = c->timeout_us, .mutex_timeout_ms = c->mutex_timeout_ms};
  for (unsigned int cs = 0; cs < 2; cs++)
    if (r.device_mask & (1u << cs))
      {
        master.devices[master.device_count++] = (struct bcm2711_spi_device_s)
          {.id = c->device_id[cs], .chip_select = cs, .mode = r.devices[cs].mode,
           .maximum_frequency = r.devices[cs].maximum_frequency};
      }

  bus->identity = bus;
  bus->resources = r;
  bus->platform = c->platform;
  bus->parent_is_ceiling = ceiling;
  bus->platform_started = true; /* Includes partial acquisition failures. */
  ret = normal(bus->platform.acquire(bus->platform.context, &bus->resources,
                                      &bus->parent_hz));
  if (ret == 0 && !bus->parent_hz) { ret = -ERANGE; }
  master.parent_hz = bus->parent_hz;
  if (ret == 0)
    {
      ret = ceiling ?
            bcm2711_spi_master_initialize_ceiling(&bus->master, &master) :
            bcm2711_spi_master_initialize(&bus->master, &master);
    }
  for (unsigned int i = 0; ret == 0 && i < master.device_count; i++)
    {
      /* Arithmetic only, never issue this probe as a bus transaction. */
      const struct bcm2711_spi_device_s *d = &master.devices[i];
      struct bcm2711_spi_transfer_s probe =
        {.length = 1, .frequency = d->maximum_frequency,
         .mode = d->mode, .chip_select = d->chip_select};
      uint32_t divider;
      ret = bcm2711_spi_validate(&bus->master.core, &probe, &divider);
    }
  if (ret == 0)
    { ret = normal(bcm2711_pinctrl_acquire(c->pinctrl, &bus->pins, original, count)); }
  if (ret == 0) { ret = normal(bcm2711_pinctrl_apply(&bus->pins, desired, count)); }
  if (ret == 0) { bus->ready = true; return 0; }

  bus->error = ret;
  int cleanup = close_resources(bus, false);
  if (cleanup != 0)
    { bus->cleanup_error = cleanup; bus->fault = true; return -EUCLEAN; }
  memset(bus, 0, sizeof(*bus));
  return ret;
}

int raspi4b_spi_bus_initialize(struct raspi4b_spi_bus_s *bus,
                               const struct raspi4b_spi_bus_config_s *c)
{
  return initialize(bus, c, false);
}

int raspi4b_spi_bus_initialize_ceiling(struct raspi4b_spi_bus_s *bus,
                               const struct raspi4b_spi_bus_config_s *c)
{
  return initialize(bus, c, true);
}
