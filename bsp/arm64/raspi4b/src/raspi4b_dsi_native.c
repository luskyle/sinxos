/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_native.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_dsi_native.h"

#define DSI0_BASE 0x7e209000u
#define DSI0_SIZE 0x78u
#define DSI1_BASE 0x7e700000u
#define DSI1_SIZE 0x8cu

static bool native_valid(const struct raspi4b_dsi_native_s *native)
{
  return native != NULL && native->identity == native && native->ready;
}

static bool native_read_offset(unsigned int index, uint32_t offset)
{
  if (index == 0u)
    {
      switch (offset)
        {
          case 0x00u:
          case 0x04u:
          case 0x08u:
          case 0x0cu:
          case 0x14u:
          case 0x18u:
          case 0x1cu:
          case 0x20u:
          case 0x24u:
          case 0x28u:
          case 0x2cu:
          case 0x30u:
          case 0x34u:
          case 0x38u:
          case 0x3cu:
          case 0x40u:
          case 0x44u:
          case 0x48u:
          case 0x4cu:
          case 0x50u:
          case 0x54u:
          case 0x58u:
          case 0x5cu:
          case 0x60u:
          case 0x64u:
          case 0x68u:
          case 0x74u: /* DSI_ID is read-only. */
            return true;

          default:
            return false;
        }
    }

  switch (offset)
    {
      case 0x00u:
      case 0x04u:
      case 0x08u:
      case 0x14u:
      case 0x1cu:
      case 0x20u:
      case 0x28u:
      case 0x2cu:
      case 0x30u:
      case 0x34u:
      case 0x38u:
      case 0x3cu:
      case 0x40u:
      case 0x44u:
      case 0x48u:
      case 0x4cu:
      case 0x50u:
      case 0x54u:
      case 0x58u:
      case 0x5cu:
      case 0x60u:
      case 0x64u:
      case 0x68u:
      case 0x6cu:
      case 0x70u:
      case 0x74u:
      case 0x8cu: /* DSI_ID is read-only. */
        return true;

      default:
        return false;
    }
}

static bool native_write_offset(unsigned int index, uint32_t offset)
{
  return !((index == 0u && offset == 0x74u) ||
           (index == 1u && offset == 0x8cu)) &&
         native_read_offset(index, offset);
}

static int native_read32(void *context, uintptr_t base, uint32_t offset,
                         uint32_t *value)
{
  struct raspi4b_dsi_native_s *native = context;
  uint32_t result;
  bool one_past_id;

  one_past_id = native != NULL &&
    native->controller.config.variant == BCM2711_DSI1 &&
    offset == native->size;
  if (!native_valid(native) || value == NULL || base != native->base ||
      (offset & 3u) != 0u ||
      (offset > native->size - sizeof(uint32_t) && !one_past_id) ||
      !native_read_offset(native->controller.config.variant, offset))
    {
      return -EINVAL;
    }
  result = getreg32((unsigned long)(base + offset));
  if (result == UINT32_MAX)
    {
      return -EIO;
    }
  *value = result;
  return 0;
}

static int native_write32(void *context, uintptr_t base, uint32_t offset,
                          uint32_t value)
{
  struct raspi4b_dsi_native_s *native = context;

  if (!native_valid(native) || base != native->base ||
      (offset & 3u) != 0u || offset > native->size - sizeof(uint32_t) ||
      !native_write_offset(native->controller.config.variant, offset))
    {
      return -EINVAL;
    }
  putreg32(value, (unsigned long)(base + offset));
  return 0;
}

static void native_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static int native_delay(void *context, unsigned int microseconds)
{
  (void)context;
  if (microseconds == 0u)
    {
      return -EINVAL;
    }
  up_udelay(microseconds);
  return 0;
}

static const struct bcm2711_dsi_ops_s g_native_ops =
{
  .read32 = native_read32,
  .write32 = native_write32,
  .barrier = native_barrier,
  .delay_us = native_delay,
  .context = NULL
};

int raspi4b_dsi_native_initialize(
  struct raspi4b_dsi_native_s *native,
  const struct raspi4b_csi_dsi_resources_s *resources, unsigned int index,
  enum bcm2711_dsi_format_e format)
{
  const struct raspi4b_dsi_resources_s *dsi;
  struct bcm2711_dsi_config_s config;
  struct bcm2711_dsi_ops_s ops = g_native_ops;
  uintptr_t expected_base;
  size_t expected_size;
  unsigned int expected_irq;
  uint32_t expected_phy;
  uint32_t expected_escape;
  uint32_t expected_pixel;
  uint8_t expected_power;
  int ret;

  if (native == NULL || resources == NULL || index >= 2u)
    {
      return -EINVAL;
    }
  if (native->identity != NULL)
    {
      return -EBUSY;
    }
  dsi = &resources->dsi[index];
  expected_base = index == 0u ? DSI0_BASE : DSI1_BASE;
  expected_size = index == 0u ? DSI0_SIZE : DSI1_SIZE;
  expected_irq = index == 0u ? 132u : 140u;
  expected_phy = index == 0u ? 34u : 35u;
  expected_escape = index == 0u ? 47u : 48u;
  expected_pixel = index == 0u ? 49u : 50u;
  expected_power = index == 0u ? 17u : 18u;
  if (!dsi->present || !dsi->active || dsi->base != expected_base ||
      dsi->size != expected_size || dsi->irq != expected_irq ||
      dsi->phy_clock != expected_phy || dsi->escape_clock != expected_escape ||
      dsi->pixel_clock != expected_pixel ||
      dsi->power_domain != expected_power || dsi->lane_count == 0u ||
      dsi->lane_count > BCM2711_DSI_MAX_LANES)
    {
      return -ENODEV;
    }

  memset(native, 0, sizeof(*native));
  native->base = dsi->base;
  native->size = dsi->size;
  native->irq = dsi->irq;
  native->phy_clock = dsi->phy_clock;
  native->escape_clock = dsi->escape_clock;
  native->pixel_clock = dsi->pixel_clock;
  native->power_domain = dsi->power_domain;
  native->lanes = dsi->lane_count;
  native->clock_noncontinuous = dsi->clock_noncontinuous;
  config.variant = index == 0u ? BCM2711_DSI0 : BCM2711_DSI1;
  config.format = format;
  config.lanes = (uint8_t)dsi->lane_count;
  config.clock_noncontinuous = dsi->clock_noncontinuous;
  ops.context = native;
  ret = bcm2711_dsi_initialize(&native->controller, &ops, native->base,
                               &config);
  if (ret < 0)
    {
      memset(native, 0, sizeof(*native));
      return ret;
    }
  native->identity = native;
  native->ready = true;
  return 0;
}

const struct bcm2711_dsi_ops_s *raspi4b_dsi_native_ops(void)
{
  return &g_native_ops;
}
