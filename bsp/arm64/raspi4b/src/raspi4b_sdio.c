/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_sdio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/arch/arch.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "drivers/clock/bcm2711_cprman.h"
#include "drivers/gpio/bcm2835_firmware_gpio.h"
#include "drivers/mmc/sdhci_sdio.h"

#include "raspi4b_clock.h"
#include "raspi4b_mailbox.h"
#include "raspi4b_sdio.h"

#define SDIO_MMIO_BASE     (CONFIG_DEVICEIO_BASEADDR + 0x300000u)
#define SDIO_MMIO_SIZE     0x100u
#define SDIO_MAX_CLOCK_HZ  100000000u
#define SDIO_WL_ON_LINE    1u

static uint32_t sdio_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int sdio_node_compatible(const void *fdt, int node,
                                const char *compatible)
{
  int match = -1;

  while ((match = dtb_next_compatible(fdt, match, compatible)) >= 0)
    {
      if (match == node)
        {
          return 1;
        }
    }

  return match == DTB_ERR_NOTFOUND ? 0 : match;
}

static int sdio_property_u32(const void *fdt, int node,
                             const char *name, uint32_t *value)
{
  const unsigned char *property;
  int length;

  property = dtb_property(fdt, node, name, &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : length;
    }

  if (length != 4)
    {
      return -EINVAL;
    }

  *value = sdio_be32(property);
  return 0;
}

static int sdio_validate_pinctrl(const void *fdt, int node)
{
  static const uint32_t expected_pins[6] =
    { 34, 35, 36, 37, 38, 39 };
  static const uint32_t expected_pull[6] =
    { 0, 2, 2, 2, 2, 2 };
  const unsigned char *property;
  uint32_t phandle;
  unsigned int i;
  int length;
  int pins;

  property = dtb_property(fdt, node, "pinctrl-0", &length);
  if (property == NULL || length != 4)
    {
      return -EINVAL;
    }

  phandle = sdio_be32(property);
  pins = dtb_phandle_node(fdt, phandle);
  if (pins < 0)
    {
      return pins;
    }

  property = dtb_property(fdt, pins, "brcm,pins", &length);
  if (property == NULL || length != 24)
    {
      return -EINVAL;
    }

  for (i = 0; i < 6; i++)
    {
      if (sdio_be32(property + i * 4) != expected_pins[i])
        {
          return -EINVAL;
        }
    }

  if (sdio_property_u32(fdt, pins, "brcm,function",
                        &phandle) < 0 || phandle != 7u)
    {
      return -EINVAL;
    }

  property = dtb_property(fdt, pins, "brcm,pull", &length);
  if (property == NULL || length != 24)
    {
      return -EINVAL;
    }

  for (i = 0; i < 6; i++)
    {
      if (sdio_be32(property + i * 4) != expected_pull[i])
        {
          return -EINVAL;
        }
    }

  return 0;
}

int raspi4b_sdio_discover(const void *fdt, unsigned int fdt_size,
                          struct raspi4b_sdio_resources_s *resources)
{
  struct raspi4b_sdio_resources_s result;
  const unsigned char *property;
  unsigned long long address;
  unsigned long long size;
  uint32_t cells;
  int cprman;
  int dma;
  int dma_node;
  int length;
  int node;
  int soc;
  int ret;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  node = dtb_path_offset(fdt, "/soc/mmcnr@7e300000");
  soc = dtb_path_offset(fdt, "/soc");
  if (node < 0 || soc < 0 || dtb_parent(fdt, node) != soc ||
      dtb_parent(fdt, soc) != 0 ||
      dtb_node_available_recursive(fdt, node) != 1 ||
      sdio_node_compatible(fdt, node, "brcm,bcm2835-mmc") != 1 ||
      sdio_node_compatible(fdt, node, "brcm,bcm2835-sdhci") != 1)
    {
      return -ENODEV;
    }

  ret = dtb_translate_reg(fdt, node, 0, &address, &size);
  if (ret < 0 || address != SDIO_MMIO_BASE ||
      size < SDIO_MMIO_SIZE || size > SDIO_MMIO_SIZE ||
      dtb_reg(fdt, node, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  result.address = SDIO_MMIO_BASE;
  result.size = SDIO_MMIO_SIZE;
  ret = dtb_gicv2_interrupt(fdt, node, 0, &result.irq,
                            &result.irq_flags);
  if (ret < 0 || result.irq != 158u || result.irq_flags != 4u ||
      dtb_gicv2_interrupt(fdt, node, 1, &result.irq,
                          &result.irq_flags) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  if (dtb_property(fdt, node, "non-removable", &length) == NULL ||
      length != 0 ||
      sdio_property_u32(fdt, node, "bus-width", &cells) < 0 ||
      cells != 4u)
    {
      return -EINVAL;
    }

  ret = sdio_validate_pinctrl(fdt, node);
  if (ret < 0)
    {
      return ret;
    }

  property = dtb_property(fdt, node, "clocks", &length);
  if (property == NULL || length != 8)
    {
      return -EINVAL;
    }

  cprman = dtb_phandle_node(fdt, sdio_be32(property));
  if (cprman < 0 ||
      sdio_node_compatible(fdt, cprman, "brcm,bcm2711-cprman") != 1 ||
      sdio_be32(property + 4) != BCM2711_CPRMAN_CLOCK_EMMC)
    {
      return -EINVAL;
    }

  result.clock_id = BCM2711_CPRMAN_CLOCK_EMMC;

  property = dtb_property(fdt, node, "dmas", &length);
  if (property == NULL || length != 8)
    {
      return -EINVAL;
    }

  dma_node = dtb_phandle_node(fdt, sdio_be32(property));
  if (dma_node < 0 ||
      (sdio_node_compatible(fdt, dma_node, "brcm,bcm2835-dma") != 1 &&
       sdio_node_compatible(fdt, dma_node, "brcm,bcm2711-dma") != 1))
    {
      return -EINVAL;
    }

  dma = sdio_be32(property + 4);
  if (dma != 11u)
    {
      return -EINVAL;
    }

  result.dma_channel = (unsigned int)dma;

  property = dtb_property(fdt, node, "dma-names", &length);
  if (property == NULL || length != 6 ||
      memcmp(property, "rx-tx", 6) != 0)
    {
      return -EINVAL;
    }

  *resources = result;
  return 0;
}

static uint32_t sdio_reg_read(void *context, unsigned int offset)
{
  return *(volatile uint32_t *)((uintptr_t)context + offset);
}

static void sdio_reg_write(void *context, unsigned int offset, uint32_t value)
{
  *(volatile uint32_t *)((uintptr_t)context + offset) = value;
  up_udelay(20);
}

static void sdio_delay(void *context, unsigned int microseconds)
{
  (void)context;
  up_udelay(microseconds);
}

int raspi4b_sdio_selftest(struct raspi4b_sdio_test_result_s *result)
{
  struct raspi4b_sdio_resources_s resources;
  struct raspi4b_sdio_test_result_s local;
  struct bcm2711_cprman_s *cprman;
  struct bcm2711_cprman_clock_info_s clock;
  struct bcm2835_firmware_gpio_s gpio;
  struct sdhci_sdio_ops_s ops;
  struct sdhci_sdio_config_s config;
  struct sdhci_sdio_host_s host;
  struct sdhci_sdio_info_s info;
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
  bool wl_before;
  bool wl_changed = false;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }

  memset(&local, 0, sizeof(local));
  ret = raspi4b_sdio_discover(fdt_get(), fdt_get_size(), &resources);
  if (ret < 0)
    {
      return ret;
    }

  ret = raspi4b_clock_initialize();
  if (ret < 0)
    {
      return ret;
    }

  ret = raspi4b_clock_cprman(&cprman);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcm2711_cprman_get_clock(cprman, resources.clock_id, &clock);
  if (ret < 0)
    {
      return ret;
    }

  local.clock_ctl_before = clock.ctl;
  local.clock_div_before = clock.div;
  local.clock_was_enabled = clock.enabled;
  ret = bcm2711_cprman_enable_clock(cprman, resources.clock_id,
                                    SDIO_MAX_CLOCK_HZ);
  if (ret < 0)
    {
      return ret;
    }

  up_udelay(1000);
  ret = bcm2711_cprman_get_clock(cprman, resources.clock_id, &clock);
  if (ret < 0)
    {
      return ret;
    }

  local.clock_enabled = clock.enabled;
  local.clock_rate_after = clock.rate_hz > UINT32_MAX ?
                           UINT32_MAX : (uint32_t)clock.rate_hz;
  if (!local.clock_enabled)
    {
      return -EIO;
    }

  ret = raspi4b_mailbox_initialize(&mailbox_base, &mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcm2835_firmware_gpio_initialize(&gpio, mailbox_base,
                                         mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcm2835_firmware_gpio_get_state(&gpio, SDIO_WL_ON_LINE,
                                        &wl_before);
  if (ret < 0)
    {
      return ret;
    }

  local.wl_before = wl_before;
  local.wl_during = wl_before;
  if (!wl_before)
    {
      ret = bcm2835_firmware_gpio_set_state(&gpio, SDIO_WL_ON_LINE, true);
      if (ret < 0)
        {
          return ret;
        }

      wl_changed = true;
      ret = bcm2835_firmware_gpio_get_state(&gpio, SDIO_WL_ON_LINE,
                                            &local.wl_during);
      if (ret < 0)
        {
          return ret;
        }

      if (!local.wl_during)
        {
          return -EIO;
        }
    }

  up_udelay(10000);
  memset(&ops, 0, sizeof(ops));
  ops.read = sdio_reg_read;
  ops.write = sdio_reg_write;
  ops.delay_us = sdio_delay;
  ops.context = (void *)(uintptr_t)resources.address;
  memset(&config, 0, sizeof(config));

  /* bcm2835-sdhci reports no capability register contents; use the same
   * 3.3 V/high-speed/1024-byte block capabilities as Linux sdhci-iproc and
   * the clock framework rate from CPRMAN.
   */

  config.capabilities = (1u << 24) | (1u << 21) | (1u << 16);
  config.base_clock_hz = local.clock_rate_after;
  ret = sdhci_sdio_initialize(&host, &ops, &config, &info);
  local.version = host.version;
  local.capabilities = host.capabilities;
  local.last_status = host.last_status;
  local.last_response = host.last_response;
  local.stage = info.stage;
  local.ocr = info.ocr;
  local.rca = info.rca;
  local.cis_pointer = info.cis_pointer;
  local.function_count = info.function_count;
  memcpy(local.cccr, info.cccr, sizeof(local.cccr));
  memcpy(local.cis, info.cis, sizeof(local.cis));
  memcpy(local.fbr, info.fbr, sizeof(local.fbr));

  if (wl_changed)
    {
      int restore = bcm2835_firmware_gpio_set_state(&gpio,
                                                    SDIO_WL_ON_LINE, false);
      if (restore < 0 && ret == 0)
        {
          ret = restore;
        }

      if (restore == 0)
        {
          bool state = true;

          if (bcm2835_firmware_gpio_get_state(&gpio, SDIO_WL_ON_LINE,
                                              &state) == 0 &&
              !state)
            {
              local.wl_restored = true;
            }
          else if (ret == 0)
            {
              ret = -EIO;
            }
        }
    }
  else
    {
      local.wl_restored = true;
    }

  *result = local;
  return ret;
}
