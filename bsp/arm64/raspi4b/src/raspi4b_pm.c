/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pm.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "drivers/power/raspi_firmware_power.h"
#include "drivers/watchdog/bcm2835_pm_wdt.h"
#include "drivers/watchdog/bcm2835_pm_wdt_dev.h"

#include "raspi4b_mailbox.h"
#include "raspi4b_pm.h"

#define PM_MMIO_BASE       (CONFIG_DEVICEIO_BASEADDR + 0x100000u)
#define PM_MMIO_SIZE       0x114u
#define ASB_MMIO_BASE      (CONFIG_DEVICEIO_BASEADDR + 0xa000u)
#define ASB_MMIO_SIZE      0x24u
#define RPIVID_MMIO_BASE   (CONFIG_DEVICEIO_BASEADDR + 0xc11000u)
#define RPIVID_MMIO_SIZE   0x20u

struct raspi4b_pm_state_s
{
  struct bcm2835_pm_wdt_dev_s device;
  struct raspi_firmware_power_s power;
  unsigned int clock_count;
  unsigned int reg_count;
  int ready;
};

static struct raspi4b_pm_state_s g_pm;

struct raspi_firmware_power_s *raspi4b_pm_firmware_power(void)
{
  return g_pm.ready ? &g_pm.power : NULL;
}

static uint32_t pm_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int pm_node_compatible(const void *fdt, int node,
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

static int pm_property_u32(const void *fdt, int node, const char *name,
                           uint32_t *value)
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

  *value = pm_be32(property);
  return 0;
}

int raspi4b_pm_discover(const void *fdt, unsigned int fdt_size,
                        uintptr_t mailbox_base,
                        uint32_t mailbox_bus_address)
{
  static const unsigned char expected_reg_names[] =
    "pm\0asb\0rpivid_asb";
  static const unsigned char expected_clock_names[] =
    "v3d\0peri_image\0h264\0isp";
  const unsigned char *property;
  unsigned long long address;
  unsigned long long size;
  uint32_t cells;
  int cprman;
  int firmware;
  int mailbox;
  int node;
  int power;
  int soc;
  int length;
  int i;
  int ret;

  memset(&g_pm, 0, sizeof(g_pm));
  if (fdt == NULL || mailbox_base == 0 || (mailbox_base & 3u) != 0 ||
      mailbox_bus_address == 0 || (mailbox_bus_address & 15u) != 0 ||
      dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  node = dtb_next_compatible(fdt, -1, "brcm,bcm2711-pm");
  mailbox = dtb_next_compatible(fdt, -1, "brcm,bcm2835-mbox");
  firmware = dtb_next_compatible(fdt, -1,
                                 "raspberrypi,bcm2835-firmware");
  cprman = dtb_next_compatible(fdt, -1, "brcm,bcm2711-cprman");
  power = dtb_path_offset(fdt, "/soc/power");
  soc = dtb_path_offset(fdt, "/soc");
  if (node < 0 || mailbox < 0 || firmware < 0 || cprman < 0 ||
      power < 0 || soc < 0 ||
      dtb_parent(fdt, node) != soc || dtb_parent(fdt, power) != soc ||
      dtb_next_compatible(fdt, node, "brcm,bcm2711-pm") !=
        DTB_ERR_NOTFOUND ||
      dtb_next_compatible(fdt, mailbox, "brcm,bcm2835-mbox") !=
        DTB_ERR_NOTFOUND ||
      dtb_next_compatible(fdt, firmware,
                          "raspberrypi,bcm2835-firmware") !=
        DTB_ERR_NOTFOUND ||
      dtb_node_available_recursive(fdt, node) != 1 ||
      dtb_node_available_recursive(fdt, power) != 1 ||
      pm_node_compatible(fdt, node, "brcm,bcm2835-pm-wdt") != 1 ||
      pm_node_compatible(fdt, power, "raspberrypi,bcm2835-power") != 1)
    {
      return -ENODEV;
    }

  ret = pm_property_u32(fdt, node, "#reset-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = pm_property_u32(fdt, node, "#power-domain-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  if (dtb_property(fdt, node, "system-power-controller", &length) == NULL ||
      length != 0)
    {
    return length == DTB_ERR_NOTFOUND ? -ENOENT : -EINVAL;
    }

  property = dtb_property(fdt, node, "reg-names", &length);
  if (property == NULL || length != (int)sizeof(expected_reg_names) ||
      memcmp(property, expected_reg_names, sizeof(expected_reg_names)) != 0)
    {
      return -EINVAL;
    }

  ret = dtb_translate_reg(fdt, node, 0, &address, &size);
  if (ret < 0 || address != PM_MMIO_BASE || size != PM_MMIO_SIZE)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = dtb_translate_reg(fdt, node, 1, &address, &size);
  if (ret < 0 || address != ASB_MMIO_BASE || size != ASB_MMIO_SIZE)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = dtb_translate_reg(fdt, node, 2, &address, &size);
  if (ret < 0 || address != RPIVID_MMIO_BASE ||
      size != RPIVID_MMIO_SIZE ||
      dtb_reg(fdt, node, 3, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  property = dtb_property(fdt, node, "clock-names", &length);
  if (property == NULL ||
      length != (int)sizeof(expected_clock_names) ||
      memcmp(property, expected_clock_names,
             sizeof(expected_clock_names)) != 0)
    {
      return -EINVAL;
    }

  property = dtb_property(fdt, node, "clocks", &length);
  if (property == NULL || length != 8 * (int)sizeof(uint32_t))
    {
      return -EINVAL;
    }

  for (i = 0; i < 4; i++)
    {
      if (dtb_phandle_node(fdt, pm_be32(property + i * 8)) != cprman)
        {
          return -EINVAL;
        }
    }

  g_pm.clock_count = 4;

  property = dtb_property(fdt, power, "firmware", &length);
  if (property == NULL || length != 4 ||
      dtb_phandle_node(fdt, pm_be32(property)) != firmware)
    {
      return -EINVAL;
    }

  property = dtb_property(fdt, firmware, "mboxes", &length);
  if (property == NULL || length != 4 ||
      dtb_phandle_node(fdt, pm_be32(property)) != mailbox)
    {
      return -EINVAL;
    }

  ret = bcm2835_pm_wdt_initialize(&g_pm.device.wdt, PM_MMIO_BASE,
                                  PM_MMIO_SIZE);
  if (ret < 0)
    {
      return ret;
    }

  ret = raspi_firmware_power_initialize(&g_pm.power, mailbox_base,
                                        mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  g_pm.device.timeout_ms = 10000;
  g_pm.reg_count = 3;
  g_pm.ready = 1;
  return 0;
}

int raspi4b_pm_initialize(void)
{
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
  int ret;

  ret = raspi4b_mailbox_initialize(&mailbox_base, &mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  ret = raspi4b_pm_discover(fdt_get(), fdt_get_size(),
                            mailbox_base, mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  return bcm2835_pm_wdt_register("/dev/watchdog0", &g_pm.device);
}

int raspi4b_pm_selftest(struct raspi4b_pm_test_result_s *result)
{
  struct raspi4b_pm_test_result_s local;
  uint32_t raw_wdog;
  uint32_t saved_wdog;
  uint32_t saved_rstc;
  uint32_t timeleft;
  unsigned int i;
  int running = 0;
  int ret;

  if (result == NULL || !g_pm.ready)
    {
      return result == NULL ? -EINVAL : -ENODEV;
    }

  memset(&local, 0, sizeof(local));
  {
    bool is_running;

    ret = bcm2835_pm_wdt_is_running(&g_pm.device.wdt, &is_running);
    if (ret < 0)
      {
        return ret;
      }

    local.watchdog_running = is_running;
    running = is_running;
  }

  ret = bcm2835_pm_wdt_snapshot(&g_pm.device.wdt, &saved_rstc,
                                &saved_wdog);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcm2835_pm_wdt_get_timeleft_ms(&g_pm.device.wdt, &timeleft);
  if (ret < 0)
    {
      return ret;
    }

  local.timeleft_ms = timeleft;
  if (!running)
    {
      ret = bcm2835_pm_wdt_set_timeout(&g_pm.device.wdt, 5);
      if (ret < 0)
        {
          return ret;
        }

      ret = bcm2835_pm_wdt_get_timeleft_ms(&g_pm.device.wdt, &timeleft);
      if (ret < 0)
        {
          (void)bcm2835_pm_wdt_restore_timeout(&g_pm.device.wdt,
                                               saved_wdog);
          return ret;
        }

      local.timeout_readback_ms = timeleft;
      ret = bcm2835_pm_wdt_restore_timeout(&g_pm.device.wdt, saved_wdog);
      if (ret < 0)
        {
          return ret;
        }

      if (timeleft < 4900u || timeleft > 5100u)
        {
          return -EIO;
        }
    }
  else
    {
      local.timeout_readback_ms = timeleft;
    }

  raw_wdog = 0;
  (void)raw_wdog;
  for (i = RASPI_FIRMWARE_POWER_MIN; i <= RASPI_FIRMWARE_POWER_MAX; i++)
    {
      bool on;
      bool exists;

      ret = raspi_firmware_power_get_state(&g_pm.power, i, &on, &exists);
      if (ret < 0)
        {
          return ret;
        }

      if (exists)
        {
          local.power_exists_mask |= 1u << i;
          local.power_domains++;
          if (on)
            {
              local.power_on_mask |= 1u << i;
              local.power_on++;
            }
        }
    }

  local.clock_count = g_pm.clock_count;
  local.reg_count = g_pm.reg_count;
  *result = local;
  return local.power_domains != 0 ? 0 : -ENODEV;
}
