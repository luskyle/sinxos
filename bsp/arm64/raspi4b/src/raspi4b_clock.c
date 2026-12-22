/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_clock.c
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

#include "drivers/clock/bcm2711_cprman.h"
#include "drivers/clock/firmware_clock.h"
#include "drivers/reset/firmware_reset.h"

#include "raspi4b_clock.h"
#include "raspi4b_mailbox.h"

struct raspi4b_clock_state_s
{
  struct bcm2711_cprman_s cprman;
  struct firmware_clock_s firmware_clock;
  struct firmware_reset_s firmware_reset;
  int ready;
};

static struct raspi4b_clock_state_s g_clock;

static uint32_t clock_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int clock_property_u32(const void *fdt, int node,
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

  *value = clock_be32(property);
  return 0;
}

static int clock_node_compatible(const void *fdt, int node,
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

static int clock_child_compatible(const void *fdt, int parent,
                                  const char *compatible, int *result)
{
  int child;
  int found = -1;

  for (child = dtb_first_child(fdt, parent); child >= 0;
       child = dtb_next_child(fdt, child))
    {
      int match = clock_node_compatible(fdt, child, compatible);

      if (match < 0)
        {
          return match;
        }

      if (match == 0 || dtb_node_available_recursive(fdt, child) != 1)
        {
          continue;
        }

      if (found >= 0)
        {
          return -EINVAL;
        }

      found = child;
    }

  *result = found;
  return found >= 0 ? 0 : -ENODEV;
}

static int clock_oscillator(const void *fdt, int cprman, uint32_t *oscillator)
{
  const unsigned char *property;
  uint32_t cells;
  uint32_t frequency;
  uint32_t phandle;
  int offset;
  int length;
  int node;
  int ret;
  int found = 0;

  property = dtb_property(fdt, cprman, "clocks", &length);
  if (property == NULL || length <= 0 || (length % 4) != 0)
    {
      return -EINVAL;
    }

  offset = 0;
  while (offset < length)
    {
      if (length - offset < 4)
        {
          return -EINVAL;
        }

      phandle = clock_be32(property + offset);
      offset += 4;
      node = dtb_phandle_node(fdt, phandle);
      if (node < 0)
        {
          return node;
        }

      ret = clock_property_u32(fdt, node, "#clock-cells", &cells);
      if (ret < 0 || cells > 4u ||
          (cells * 4u) > (uint32_t)(length - offset))
        {
          return ret < 0 ? ret : -EINVAL;
        }

      if (cells == 0 && !found &&
          clock_node_compatible(fdt, node, "fixed-clock") == 1)
        {
          ret = clock_property_u32(fdt, node, "clock-frequency", &frequency);
          if (ret < 0 || frequency == 0)
            {
              return ret < 0 ? ret : -EINVAL;
            }

          *oscillator = frequency;
          found = 1;
        }

      offset += (int)(cells * 4u);
    }

  return found ? 0 : -ENODEV;
}

int raspi4b_clock_discover(const void *fdt, unsigned int fdt_size,
                           uintptr_t mailbox_base,
                           uint32_t mailbox_bus_address)
{
  const unsigned char *property;
  unsigned long long address;
  unsigned long long size;
  uint32_t cells;
  uint32_t osc_hz;
  int mailbox;
  int firmware;
  int clocks;
  int reset;
  int cprman;
  int soc;
  int length;
  int ret;

  /* Do not erase an unresolved gate transaction, even for an invalid DTB.
   * Its mapping and original register state are needed for explicit recovery.
   */
  if (g_clock.cprman.fault)
    {
      return -EBUSY;
    }
  memset(&g_clock, 0, sizeof(g_clock));

  if (fdt == NULL || mailbox_base == 0 || (mailbox_base & 3u) != 0 ||
      mailbox_bus_address == 0 || (mailbox_bus_address & 15u) != 0 ||
      dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  mailbox = dtb_next_compatible(fdt, -1, "brcm,bcm2835-mbox");
  firmware = dtb_next_compatible(fdt, -1,
                                 "raspberrypi,bcm2835-firmware");
  cprman = dtb_next_compatible(fdt, -1, "brcm,bcm2711-cprman");
  soc = dtb_path_offset(fdt, "/soc");
  if (mailbox < 0 || firmware < 0 || cprman < 0 || soc < 0 ||
      dtb_next_compatible(fdt, mailbox, "brcm,bcm2835-mbox") !=
        DTB_ERR_NOTFOUND ||
      dtb_next_compatible(fdt, firmware,
                          "raspberrypi,bcm2835-firmware") !=
        DTB_ERR_NOTFOUND ||
      dtb_next_compatible(fdt, cprman, "brcm,bcm2711-cprman") !=
        DTB_ERR_NOTFOUND ||
      dtb_parent(fdt, cprman) != soc ||
      dtb_node_available_recursive(fdt, cprman) != 1 ||
      dtb_node_available_recursive(fdt, firmware) != 1)
    {
      return -ENODEV;
    }

  property = dtb_property(fdt, firmware, "mboxes", &length);
  if (property == NULL || length != 4 ||
      dtb_phandle_node(fdt, clock_be32(property)) != mailbox)
    {
      return -EINVAL;
    }

  property = dtb_property(fdt, cprman, "firmware", &length);
  if (property == NULL || length != 4 ||
      dtb_phandle_node(fdt, clock_be32(property)) != firmware)
    {
      return -EINVAL;
    }

  ret = clock_property_u32(fdt, cprman, "#clock-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = dtb_translate_reg(fdt, cprman, 0, &address, &size);
  if (ret < 0 || address != CONFIG_DEVICEIO_BASEADDR + 0x101000u ||
      size != BCM2711_CPRMAN_MIN_SIZE ||
      address < CONFIG_DEVICEIO_BASEADDR ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR))
    {
      return -EINVAL;
    }

  ret = clock_child_compatible(fdt, firmware,
                               "raspberrypi,firmware-clocks", &clocks);
  if (ret < 0)
    {
      return ret;
    }

  ret = clock_child_compatible(fdt, firmware,
                               "raspberrypi,firmware-reset", &reset);
  if (ret < 0)
    {
      return ret;
    }

  ret = clock_property_u32(fdt, clocks, "#clock-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = clock_property_u32(fdt, reset, "#reset-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = clock_oscillator(fdt, cprman, &osc_hz);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcm2711_cprman_initialize(&g_clock.cprman,
                                  (volatile uint32_t *)(uintptr_t)address,
                                  (size_t)size, osc_hz);
  if (ret < 0)
    {
      return ret;
    }

  ret = firmware_clock_initialize(&g_clock.firmware_clock, mailbox_base,
                                  mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  ret = firmware_reset_initialize(&g_clock.firmware_reset, mailbox_base,
                                  mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  g_clock.ready = 1;
  return 0;
}

int raspi4b_clock_initialize(void)
{
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
  int ret;

  if (g_clock.cprman.fault)
    {
      return -EBUSY;
    }
  ret = raspi4b_mailbox_initialize(&mailbox_base, &mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  return raspi4b_clock_discover(fdt_get(), fdt_get_size(),
                                mailbox_base, mailbox_bus_address);
}

static bool clock_rate_close(uint32_t observed, uint32_t expected)
{
  uint32_t difference = observed > expected ? observed - expected :
                        expected - observed;
  uint32_t tolerance = expected / 20u;

  if (tolerance < 100000u)
    {
      tolerance = 100000u;
    }

  return difference <= tolerance;
}

int raspi4b_clock_selftest(struct raspi4b_clock_test_result_s *result)
{
  struct bcm2711_cprman_clock_info_s uart;
  struct bcm2711_cprman_clock_info_s emmc2;
  struct raspi4b_clock_test_result_s local;
  uint32_t emmc2_hz;
  uint32_t uart_hz;
  int ret;

  if (result == NULL || !g_clock.ready)
    {
      return result == NULL ? -EINVAL : -ENODEV;
    }

  memset(&local, 0, sizeof(local));
  local.oscillator_hz = g_clock.cprman.oscillator_hz;

  ret = bcm2711_cprman_get_clock(&g_clock.cprman,
                                 BCM2711_CPRMAN_CLOCK_UART, &uart);
  if (ret < 0 || uart.parent_hz == 0 || uart.rate_hz == 0 ||
      uart.rate_hz > UINT32_MAX)
    {
      return ret < 0 ? ret : -EIO;
    }

  ret = bcm2711_cprman_get_clock(&g_clock.cprman,
                                 BCM2711_CPRMAN_CLOCK_EMMC2, &emmc2);
  if (ret < 0 || emmc2.parent_hz == 0 || emmc2.rate_hz == 0 ||
      emmc2.rate_hz > UINT32_MAX)
    {
      return ret < 0 ? ret : -EIO;
    }

  ret = firmware_clock_get_rate(&g_clock.firmware_clock,
                                FIRMWARE_CLOCK_UART, &uart_hz);
  if (ret < 0)
    {
      return ret;
    }

  ret = firmware_clock_get_state(&g_clock.firmware_clock,
                                 FIRMWARE_CLOCK_UART,
                                 &local.firmware_uart_enabled);
  if (ret < 0)
    {
      return ret;
    }

  ret = firmware_clock_get_rate(&g_clock.firmware_clock,
                                FIRMWARE_CLOCK_EMMC2, &emmc2_hz);
  if (ret < 0)
    {
      return ret;
    }

  local.cprman_uart_hz = (uint32_t)uart.rate_hz;
  local.firmware_uart_hz = uart_hz;
  local.cprman_emmc2_hz = (uint32_t)emmc2.rate_hz;
  local.firmware_emmc2_hz = emmc2_hz;
  local.uart_source = uart.source;
  local.emmc2_source = emmc2.source;
  local.uart_enabled = uart.enabled;

  if (!clock_rate_close(local.cprman_uart_hz, local.firmware_uart_hz) ||
      !clock_rate_close(local.cprman_emmc2_hz, local.firmware_emmc2_hz))
    {
      return -EIO;
    }

  *result = local;
  return 0;
}

int raspi4b_clock_cprman(struct bcm2711_cprman_s **cprman)
{
  if (cprman == NULL)
    {
      return -EINVAL;
    }

  if (!g_clock.ready)
    {
      return -ENODEV;
    }

  *cprman = &g_clock.cprman;
  return 0;
}

int raspi4b_clock_firmware_measured(unsigned int clock_id,
                                    uint32_t *rate_hz)
{
  if (!g_clock.ready)
    {
      return -ENODEV;
    }
  if (g_clock.cprman.fault)
    {
      return -EUCLEAN;
    }
  return firmware_clock_get_measured_rate(&g_clock.firmware_clock,
                                          clock_id, rate_hz);
}

int raspi4b_clock_firmware_set_rate(unsigned int clock_id,
                                    uint32_t requested_hz, uint32_t *actual_hz)
{
  if (!g_clock.ready)
    {
      return -ENODEV;
    }
  if (g_clock.cprman.fault)
    {
      return -EUCLEAN;
    }
  return firmware_clock_set_rate(&g_clock.firmware_clock, clock_id,
                                 requested_hz, actual_hz);
}

int raspi4b_clock_firmware_provider(struct firmware_clock_s *provider)
{
  if (provider == NULL)
    {
      return -EINVAL;
    }
  if (!g_clock.ready)
    {
      return -ENODEV;
    }
  if (g_clock.cprman.fault)
    {
      return -EUCLEAN;
    }
  *provider = g_clock.firmware_clock;
  return 0;
}

int raspi4b_clock_bsc_observe(struct raspi4b_bsc_clock_observation_s *result)
{
  struct raspi4b_bsc_clock_observation_s local;
  struct bcm2711_cprman_clock_info_s before;
  struct bcm2711_cprman_clock_info_s after;
  int ret;
  if (result == NULL || !g_clock.ready)
    {
      return result == NULL ? -EINVAL : -ENODEV;
    }
  if (g_clock.cprman.fault)
    {
      return -EUCLEAN;
    }
  ret = bcm2711_cprman_get_clock(&g_clock.cprman,
                                 BCM2711_CPRMAN_CLOCK_VPU, &before);
  if (ret == 0)
    {
      ret = firmware_clock_get_limits(&g_clock.firmware_clock,
                                       FIRMWARE_CLOCK_CORE, &local.limits);
    }
  if (ret == 0)
    {
      ret = bcm2711_cprman_get_clock(&g_clock.cprman,
                                     BCM2711_CPRMAN_CLOCK_VPU, &after);
    }
  if (ret == 0 && (!before.enabled || !after.enabled ||
                  before.parent_hz == 0 || after.parent_hz == 0 ||
                  before.rate_hz == 0 || after.rate_hz == 0))
    {
      ret = -ENODEV;
    }
  if (ret == 0 &&
      (before.rate_hz < local.limits.minimum_hz ||
       before.rate_hz > local.limits.maximum_hz ||
       after.rate_hz < local.limits.minimum_hz ||
       after.rate_hz > local.limits.maximum_hz))
    {
      ret = -ERANGE;
    }
  if (ret == 0 && g_clock.cprman.fault)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      local.observed_before_hz = before.rate_hz;
      local.observed_after_hz = after.rate_hz;
      *result = local;
    }
  return ret;
}
