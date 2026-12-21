/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_device.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/barriers.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"
#include "raspi4b_i2s_device.h"
#include "raspi4b_clock.h"
#include "raspi4b_pinctrl.h"

static bool g_i2s_device_claimed;

static bool wraps(const void *p, size_t size)
{
  return (uintptr_t)p > UINTPTR_MAX - size;
}

static bool overlaps(const void *a, size_t as, const void *b, size_t bs)
{
  return (uintptr_t)a < (uintptr_t)b + bs &&
         (uintptr_t)b < (uintptr_t)a + as;
}

static int direct_read(void *context, unsigned int offset, uint32_t *value)
{
  volatile uint32_t *base = context;
  if (base == NULL || value == NULL || (offset & 3u) != 0 ||
      offset >= 0x24u)
    {
      return -EINVAL;
    }
  *value = base[offset / sizeof(uint32_t)];
  return 0;
}

static int direct_write(void *context, unsigned int offset, uint32_t value)
{
  volatile uint32_t *base = context;
  if (base == NULL || (offset & 3u) != 0 || offset >= 0x24u)
    {
      return -EINVAL;
    }
  base[offset / sizeof(uint32_t)] = value;
  return 0;
}

static void direct_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static uint64_t direct_now_us(void *context)
{
  (void)context;
#if defined(__aarch64__)
  uint64_t count;
  uint64_t frequency;
  __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (count));
  __asm__ volatile ("mrs %0, cntfrq_el0" : "=r" (frequency));
  if (frequency == 0)
    {
      return 0;
    }
  return (count / frequency) * 1000000u +
         ((count % frequency) * 1000000u) / frequency;
#else
  return 0;
#endif
}

static void direct_relax(void *context)
{
  (void)context;
  up_udelay(1);
}

static int pcm_read(void *context, unsigned int offset, uint32_t *value)
{
  struct bcm2711_cprman_s *cprman = context;
  if (cprman == NULL || cprman->identity != cprman ||
      cprman->base == NULL || value == NULL ||
      (offset != 0x098u && offset != 0x09cu))
    {
      return -EINVAL;
    }
  *value = cprman->base[offset / sizeof(uint32_t)];
  return 0;
}

static int pcm_write(void *context, unsigned int offset, uint32_t value)
{
  struct bcm2711_cprman_s *cprman = context;
  if (cprman == NULL || cprman->identity != cprman ||
      cprman->base == NULL || (offset != 0x098u && offset != 0x09cu))
    {
      return -EINVAL;
    }
  cprman->base[offset / sizeof(uint32_t)] = value;
  return 0;
}

static void pcm_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static void pcm_relax(void *context)
{
  (void)context;
  up_udelay(1);
}

static bool all_io_null(const struct raspi4b_i2s_io_s *io)
{
  return io->read == NULL && io->write == NULL && io->barrier == NULL &&
         io->now_us == NULL && io->relax == NULL;
}

static bool complete_io(const struct raspi4b_i2s_io_s *io)
{
  return io->read != NULL && io->write != NULL && io->barrier != NULL &&
         io->now_us != NULL && io->relax != NULL;
}

static bool all_pcm_null(const struct bcm2711_pcm_clock_ops_s *ops)
{
  return ops->read == NULL && ops->write == NULL &&
         ops->barrier == NULL && ops->relax == NULL &&
         ops->parent_hz == NULL;
}

int raspi4b_i2s_device_initialize(
  struct raspi4b_i2s_device_s *device,
  const struct raspi4b_i2s_device_config_s *config)
{
  if (device == NULL || config == NULL || wraps(config, sizeof(*config)) ||
      overlaps(config, sizeof(*config), device, sizeof(*device)) ||
      config->cprman == NULL)
    {
      return -EINVAL;
    }
  if (device->ready || device->bus.identity != NULL)
    {
      return -EBUSY;
    }
  if (g_i2s_device_claimed)
    {
      return -EBUSY;
    }
  if ((!all_io_null(&config->io) && !complete_io(&config->io)) ||
      (!all_pcm_null(&config->pcm_ops) &&
       (config->pcm_ops.read == NULL || config->pcm_ops.write == NULL ||
        config->pcm_ops.barrier == NULL || config->pcm_ops.relax == NULL)))
    {
      return -EINVAL;
    }

  struct raspi4b_i2s_resources_s resources;
  g_i2s_device_claimed = true;
  int ret = raspi4b_i2s_resources(config->fdt, config->fdt_size,
                                  &resources);
  if (ret < 0)
    {
      g_i2s_device_claimed = false;
      return ret;
    }
  struct bcm2711_pinctrl_s *pinctrl = config->pinctrl;
  if (pinctrl == NULL)
    {
      ret = raspi4b_pinctrl_enable_writes();
      if (ret == 0)
        {
          ret = raspi4b_pinctrl_controller(&pinctrl);
        }
      if (ret < 0)
        {
          g_i2s_device_claimed = false;
          return ret;
        }
    }

  struct raspi4b_i2s_device_s local;
  memset(&local, 0, sizeof(local));
  local.resources = resources;
  ret = raspi4b_i2s_bus_snapshot_pins(pinctrl, &resources,
                                      local.original);
  if (ret < 0)
    {
      g_i2s_device_claimed = false;
      return ret;
    }
  struct bcm2711_pcm_clock_ops_s pcm = config->pcm_ops;
  if (all_pcm_null(&pcm))
    {
      pcm = (struct bcm2711_pcm_clock_ops_s)
        {pcm_read, pcm_write, pcm_barrier, pcm_relax, config->cprman,
         NULL, config->cprman};
    }
  ret = raspi4b_i2s_clock_configure_observed(
    &local.clock, config->parent_hz, config->source, &pcm, config->cprman);
  if (ret < 0)
    {
      g_i2s_device_claimed = false;
      return ret;
    }

  struct raspi4b_i2s_bus_config_s bus;
  memset(&bus, 0, sizeof(bus));
  bus.fdt = config->fdt;
  bus.fdt_size = config->fdt_size;
  bus.mmio_base = resources.base;
  bus.mmio_size = resources.size;
  bus.io = config->io;
  if (all_io_null(&bus.io))
    {
      bus.io = (struct raspi4b_i2s_io_s)
        {direct_read, direct_write, direct_barrier, direct_now_us,
         direct_relax, (void *)(uintptr_t)resources.base};
    }
  bus.pinctrl = pinctrl;
  memcpy(bus.original, local.original,
         sizeof(bus.original));
  ret = raspi4b_i2s_clock_platform(&local.clock, &bus.platform);
  if (ret == 0)
    {
      ret = raspi4b_i2s_bus_initialize(&local.bus, &bus);
    }
  if (ret < 0 && local.bus.identity == NULL)
    {
      g_i2s_device_claimed = false;
      return ret;
    }
  struct bcm2711_pin_lease_s **lease_link = NULL;
  if (local.bus.pins.active)
    {
      lease_link = &pinctrl->leases;
      while (*lease_link != NULL && *lease_link != &local.bus.pins)
        {
          lease_link = &(*lease_link)->next;
        }
      if (*lease_link != &local.bus.pins)
        {
          g_i2s_device_claimed = false;
          return -EUCLEAN;
        }
    }
  local.ready = true;
  *device = local;
  /* Publish and repair every self/pair reference that was created against
   * the local composition object. No caller-visible object is touched until
   * the complete lifecycle has initialized successfully.
   */
  device->bus.identity = &device->bus;
  if (device->bus.core.identity != NULL)
    {
      device->bus.core.identity = &device->bus.core;
    }
  device->bus.core.ops.context = &device->bus;
  device->bus.platform.context = &device->clock;
  if (device->clock.pcm.identity != NULL)
    {
      device->clock.pcm.identity = &device->clock.pcm;
    }
  if (lease_link != NULL)
    {
      *lease_link = &device->bus.pins;
    }
  return ret;
}

int raspi4b_i2s_device_initialize_board(struct raspi4b_i2s_device_s *device,
                                        unsigned int source)
{
  if (device == NULL || (source != 1u && source != 6u))
    {
      return -EINVAL;
    }
  struct bcm2711_cprman_s *cprman;
  int ret = raspi4b_clock_cprman(&cprman);
  if (ret < 0)
    {
      return ret;
    }
  uint32_t parent_hz;
  ret = bcm2711_cprman_pcm_parent_hz(cprman, source, &parent_hz);
  if (ret < 0)
    {
      return ret;
    }
  struct raspi4b_i2s_device_config_s config;
  memset(&config, 0, sizeof(config));
  config.fdt = fdt_get();
  config.fdt_size = fdt_get_size();
  config.parent_hz = parent_hz;
  config.source = source;
  config.cprman = cprman;
  return raspi4b_i2s_device_initialize(device, &config);
}

int raspi4b_i2s_device_apply(struct raspi4b_i2s_device_s *device,
                             const struct bcm2835_i2s_config_s *config)
{
  return device == NULL || !device->ready ? -ENODEV :
         raspi4b_i2s_bus_apply(&device->bus, config);
}

int raspi4b_i2s_device_write(struct raspi4b_i2s_device_s *device,
                             const uint32_t *words, size_t count,
                             unsigned int timeout_us)
{
  return device == NULL || !device->ready ? -ENODEV :
         raspi4b_i2s_bus_write(&device->bus, words, count, timeout_us);
}

int raspi4b_i2s_device_read(struct raspi4b_i2s_device_s *device,
                            uint32_t *words, size_t count,
                            unsigned int timeout_us)
{
  return device == NULL || !device->ready ? -ENODEV :
         raspi4b_i2s_bus_read(&device->bus, words, count, timeout_us);
}

int raspi4b_i2s_device_restore(struct raspi4b_i2s_device_s *device)
{
  return device == NULL || !device->ready ? -ENODEV :
         raspi4b_i2s_bus_restore(&device->bus);
}

static int close_device(struct raspi4b_i2s_device_s *device, bool recover)
{
  if (device == NULL || !device->ready)
    {
      return -ENODEV;
    }
  int ret = recover ? raspi4b_i2s_bus_recover_close(&device->bus) :
                      raspi4b_i2s_bus_close(&device->bus);
  if (ret == 0)
    {
      g_i2s_device_claimed = false;
      memset(device, 0, sizeof(*device));
    }
  return ret;
}

int raspi4b_i2s_device_close(struct raspi4b_i2s_device_s *device)
{
  return close_device(device, false);
}

int raspi4b_i2s_device_recover_close(struct raspi4b_i2s_device_s *device)
{
  return close_device(device, true);
}
