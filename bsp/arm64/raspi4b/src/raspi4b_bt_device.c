/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_device.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/barriers.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"
#include "raspi4b_bt_device.h"
#ifdef CONFIG_RASPI4B_AUX_IRQ
#include "raspi4b_aux_irq_board.h"
#endif
#include "raspi4b_clock.h"
#include "raspi4b_mailbox.h"
#include "raspi4b_pinctrl.h"

static bool g_bt_device_claimed;

static bool valid(struct raspi4b_bt_device_s *device)
{
  return device != NULL && device->identity == device;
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

static int finish_initialize(struct raspi4b_bt_device_s *device,
                             struct raspi4b_bt_bus_config_s *config)
{
  int ret = raspi4b_bt_bus_initialize(&device->bus, config);
  if (ret == 0)
    {
      device->ready = true;
      device->fault = false;
      return 0;
    }
  if (device->bus.identity != NULL)
    {
      device->fault = true;
      return ret;
    }
#ifdef CONFIG_RASPI4B_AUX_IRQ
  if (device->aux_irq.identity != NULL)
    {
      int cleanup = raspi4b_aux_irq_close(&device->aux_irq);
      if (cleanup < 0)
        {
          device->fault = true;
          return -EUCLEAN;
        }
    }
#endif
  memset(device, 0, sizeof(*device));
  g_bt_device_claimed = false;
  return ret;
}

static int begin_initialize(struct raspi4b_bt_device_s *device)
{
  if (device == NULL || device->identity != NULL || g_bt_device_claimed)
    {
      return -EBUSY;
    }
  g_bt_device_claimed = true;
  device->identity = device;
  return 0;
}

static int fail_before_bus(struct raspi4b_bt_device_s *device, int error)
{
  memset(device, 0, sizeof(*device));
  g_bt_device_claimed = false;
  return error;
}

int raspi4b_bt_device_initialize(
  struct raspi4b_bt_device_s *device,
  const struct raspi4b_bt_device_config_s *config)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (device == NULL || config == NULL || wraps(config, sizeof(*config)) ||
      overlaps(config, sizeof(*config), device, sizeof(*device)))
    {
      return -EINVAL;
    }
  int ret = begin_initialize(device);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_bt_provider_initialize(&device->provider, &config->provider);
  if (ret == 0)
    {
      ret = raspi4b_bt_provider_platform(&device->provider,
                                         &device->platform);
    }
  if (ret < 0)
    {
      return fail_before_bus(device, ret);
    }

  struct raspi4b_bt_bus_config_s bus =
  {
    .fdt = config->fdt,
    .fdt_size = config->fdt_size,
    .mmio_base = config->mmio_base,
    .mmio_size = config->mmio_size,
    .io = config->io,
    .pinctrl = config->pinctrl,
    .platform = device->platform
  };
  memcpy(bus.original_console, config->original_console,
         sizeof(bus.original_console));
  memcpy(bus.original_bt, config->original_bt, sizeof(bus.original_bt));
  return finish_initialize(device, &bus);
}

static int direct_read(void *context, unsigned int offset, uint32_t *value)
{
  volatile uint32_t *base = context;
  if (base == NULL || value == NULL || (offset & 3u) != 0 || offset >= 0x40u)
    {
      return -EINVAL;
    }
  *value = base[offset / sizeof(uint32_t)];
  return 0;
}

static int direct_write(void *context, unsigned int offset, uint32_t value)
{
  volatile uint32_t *base = context;
  if (base == NULL || (offset & 3u) != 0 || offset >= 0x40u)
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

int raspi4b_bt_device_initialize_board(
  struct raspi4b_bt_device_s *device, uint32_t parent_hz)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (device == NULL || parent_hz == 0)
    {
      return -EINVAL;
    }
  if (device->identity != NULL || g_bt_device_claimed)
    {
      return -EBUSY;
    }
  const void *fdt = fdt_get();
  unsigned int size = fdt_get_size();
  if (fdt == NULL || size == 0)
    {
      return -ENODEV;
    }
  struct raspi4b_bt_resources_s resources;
  int ret = raspi4b_bt_resources(fdt, size, &resources);
  if (ret < 0)
    {
      return ret;
    }
  struct bcm2711_cprman_s *cprman;
  ret = raspi4b_clock_cprman(&cprman);
  if (ret < 0)
    {
      return ret;
    }
  uintptr_t mailbox;
  uint32_t mailbox_bus_address;
  ret = raspi4b_mailbox_initialize(&mailbox, &mailbox_bus_address);
  struct bcm2835_firmware_gpio_s gpio;
  if (ret == 0)
    {
      ret = bcm2835_firmware_gpio_initialize(&gpio, mailbox,
                                             mailbox_bus_address);
    }
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_pinctrl_enable_writes();
  struct bcm2711_pinctrl_s *pinctrl;
  if (ret == 0)
    {
      ret = raspi4b_pinctrl_controller(&pinctrl);
    }
  if (ret < 0)
    {
      return ret;
    }

  struct raspi4b_bt_device_config_s config;
  memset(&config, 0, sizeof(config));
  config.fdt = fdt;
  config.fdt_size = size;
  config.mmio_base = resources.base;
  config.mmio_size = resources.size;
  config.io = (struct raspi4b_bt_io_s)
    {
      direct_read, direct_write, direct_barrier, direct_now_us,
      direct_relax, (void *)(uintptr_t)resources.base
    };
  config.pinctrl = pinctrl;
  config.provider.aux_base = resources.aux_base;
  config.provider.aux_size = resources.aux_size;
  config.provider.parent_hz = parent_hz;
  for (unsigned int i = 0; i < RASPI4B_BT_CONSOLE_PINS; i++)
    {
      config.original_console[i].pin = 14u + i;
      ret = bcm2711_pinctrl_read(pinctrl, 14u + i,
                                 &config.original_console[i].state);
      if (ret < 0)
        {
          return ret;
        }
    }
  for (unsigned int i = 0; i < RASPI4B_BT_PINS; i++)
    {
      config.original_bt[i].pin = 30u + i;
      ret = bcm2711_pinctrl_read(pinctrl, 30u + i,
                                 &config.original_bt[i].state);
      if (ret < 0)
        {
          return ret;
        }
    }

  ret = begin_initialize(device);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_bt_provider_initialize_board(&device->provider,
                                             resources.aux_base, cprman,
                                             &gpio, parent_hz);
  if (ret == 0)
    {
      ret = raspi4b_bt_provider_platform(&device->provider,
                                         &device->platform);
    }
  if (ret < 0)
    {
      return fail_before_bus(device, ret);
    }

#ifdef CONFIG_RASPI4B_AUX_IRQ
  ret = raspi4b_aux_irq_initialize_board(&device->aux_irq);
  if (ret == 0)
    {
      ret = raspi4b_bt_aux_irq_initialize(
        &device->bt_aux_irq, &device->aux_irq, &device->aux_uart_irq,
        direct_now_us, NULL);
    }
  if (ret == 0)
    {
      ret = raspi4b_bt_aux_irq_receive(&device->bt_aux_irq,
                                       &config.receive);
    }
  if (ret < 0)
    {
      return fail_before_bus(device, ret);
    }
#endif

  struct raspi4b_bt_bus_config_s bus =
  {
    .fdt = config.fdt,
    .fdt_size = config.fdt_size,
    .mmio_base = config.mmio_base,
    .mmio_size = config.mmio_size,
    .io = config.io,
    .pinctrl = config.pinctrl,
    .platform = device->platform,
#ifdef CONFIG_RASPI4B_AUX_IRQ
    .receive = config.receive
#endif
  };
  memcpy(bus.original_console, config.original_console,
         sizeof(bus.original_console));
  memcpy(bus.original_bt, config.original_bt, sizeof(bus.original_bt));
  return finish_initialize(device, &bus);
}

int raspi4b_bt_device_write(struct raspi4b_bt_device_s *device,
                            const uint8_t *bytes, size_t count,
                            unsigned int timeout_us)
{
  if (!valid(device))
    {
      return -ENODEV;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }
  int ret = raspi4b_bt_bus_write(&device->bus, bytes, count, timeout_us);
  if (device->bus.fault)
    {
      device->fault = true;
    }
  return ret;
}

int raspi4b_bt_device_read(struct raspi4b_bt_device_s *device,
                           uint8_t *bytes, size_t count,
                           unsigned int timeout_us)
{
  if (!valid(device))
    {
      return -ENODEV;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }
  int ret = raspi4b_bt_bus_read(&device->bus, bytes, count, timeout_us);
  if (device->bus.fault)
    {
      device->fault = true;
    }
  return ret;
}

int raspi4b_bt_device_now_us(struct raspi4b_bt_device_s *device,
                             uint64_t *now_us)
{
  if (!valid(device))
    {
      return -ENODEV;
    }
  if (now_us == NULL)
    {
      return -EINVAL;
    }
  uint64_t value = direct_now_us(NULL);
  if (value == 0)
    {
      return -ENODEV;
    }
  *now_us = value;
  return 0;
}

int raspi4b_bt_device_close(struct raspi4b_bt_device_s *device)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(device))
    {
      return -ENODEV;
    }
  int ret = raspi4b_bt_bus_close(&device->bus);
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }
#ifdef CONFIG_RASPI4B_AUX_IRQ
  if (device->aux_irq.identity != NULL)
    {
      ret = raspi4b_aux_irq_close(&device->aux_irq);
      if (ret < 0)
        {
          device->fault = true;
          return ret;
        }
    }
#endif
  memset(device, 0, sizeof(*device));
  g_bt_device_claimed = false;
  return 0;
}

int raspi4b_bt_device_recover_close(struct raspi4b_bt_device_s *device)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(device))
    {
      return -ENODEV;
    }
  if (device->bus.identity == NULL)
    {
      return -EUCLEAN;
    }
#ifdef CONFIG_RASPI4B_AUX_IRQ
  if (device->aux_irq.identity != NULL)
    {
      int ret = raspi4b_aux_irq_recover_close(&device->aux_irq);
      if (ret < 0)
        {
          device->fault = true;
          return ret;
        }
    }
#endif
  int ret = raspi4b_bt_bus_recover_close(&device->bus);
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }
  memset(device, 0, sizeof(*device));
  g_bt_device_claimed = false;
  return 0;
}
