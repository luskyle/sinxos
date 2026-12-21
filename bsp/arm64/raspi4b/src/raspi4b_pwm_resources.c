/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pwm_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"
#include "raspi4b_pwm_resources.h"

struct route_s
{
  uint8_t instance, channel, pin, function;
};

/* Official BCM2711 Peripherals table94 and PWM chapter8 external routing.
 * Raw FSEL: ALT0=4, ALT1=5, ALT5=2. GPIO52/53 are internal-only there.
 */
static const struct route_s g_routes[] =
{
  {0, 0, 12, 4}, {0, 1, 13, 4}, {0, 0, 18, 2},
  {0, 1, 19, 2}, {0, 1, 45, 4}, {1, 0, 40, 4}, {1, 1, 41, 4}
};

static int controller(const void *fdt, unsigned int instance,
                       struct raspi4b_pwm_resources_s *r)
{
  const char *path = instance == 0 ? "/soc/pwm@7e20c000" :
                                     "/soc/pwm@7e20c800";
  uint32_t offset = instance == 0 ? 0x20c000u : 0x20c800u;
  int soc = dtb_path_offset(fdt, "/soc");
  r->node = dtb_path_offset(fdt, path);
  if (soc < 0 || r->node < 0 || dtb_parent(fdt, r->node) != soc ||
      raspi4b_bus_dtb_compatible(fdt, soc, "simple-bus") != 1 ||
      raspi4b_bus_dtb_compatible(fdt, r->node, "brcm,bcm2835-pwm") != 1)
    {
      return -ENODEV;
    }
  int ret = raspi4b_bus_dtb_available(fdt, r->node);
  if (ret < 0)
    {
      return ret;
    }
  unsigned long long address, size;
  uint32_t value;
  if (dtb_address_cells(fdt, soc) != 1 || dtb_size_cells(fdt, soc) != 1 ||
      dtb_translate_reg(fdt, r->node, 0, &address, &size) < 0 ||
      address != CONFIG_DEVICEIO_BASEADDR + offset || size != 0x28u ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR) ||
      dtb_reg(fdt, r->node, 1, &address, &size) != DTB_ERR_NOTFOUND ||
      raspi4b_bus_dtb_u32(fdt, r->node, "#pwm-cells", &value) < 0 ||
      value != 3u)
    {
      return -EINVAL;
    }
  r->base = CONFIG_DEVICEIO_BASEADDR + offset;
  r->size = 0x28u;
  return 0;
}

static int resolve_clock(const void *fdt, struct raspi4b_pwm_resources_s *r)
{
  int ret = raspi4b_bus_dtb_provider(fdt, "/soc/cprman@7e101000",
                                    "brcm,bcm2711-cprman", 0x101000u, 0x2000u,
                                    &r->clock_node);
  if (ret < 0)
    {
      return ret;
    }
  uint32_t value;
  if (raspi4b_bus_dtb_u32(fdt, r->clock_node, "#clock-cells", &value) < 0 ||
      value != 1u)
    {
      return -EINVAL;
    }
  int length;
  const unsigned char *p = dtb_property(fdt, r->node, "clocks", &length);
  if (p == NULL || length != 8 ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p)) != r->clock_node ||
      raspi4b_bus_dtb_be32(p + 4) != 30u)
    {
      return -EINVAL;
    }
  r->clock_id = 30;

  /* These are DTB programming hints only. They are never treated as proof
   * of the fixed or continuous-upper bound required by the PWM core.
   */
  p = dtb_property(fdt, r->node, "assigned-clocks", &length);
  bool has_assigned_clocks = p != NULL;
  if (p != NULL && (length != 8 ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p)) != r->clock_node ||
      raspi4b_bus_dtb_be32(p + 4) != 30u))
    {
      return -EINVAL;
    }
  if (p == NULL && length != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  p = dtb_property(fdt, r->node, "assigned-clock-rates", &length);
  if (p != NULL && length == 4)
    {
      r->assigned_rate_hz = raspi4b_bus_dtb_be32(p);
    }
  if (p != NULL && (length != 4 || !r->assigned_rate_hz))
    {
      return -EINVAL;
    }
  if (p == NULL && length != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  if (has_assigned_clocks != (p != NULL))
    {
      return -EINVAL; /* Clock/rate programming hints must be paired. */
    }
  return 0;
}

static int pins(const void *fdt, struct raspi4b_pwm_resources_s *r)
{
  int ret = raspi4b_bus_dtb_provider(fdt, "/soc/gpio@7e200000",
                                    "brcm,bcm2711-gpio", 0x200000u, 0xb4u,
                                    &r->gpio_node);
  if (ret < 0)
    {
      return ret;
    }
  unsigned long long address, size;
  uint32_t cells;
  int length;
  const unsigned char *p;
  if (dtb_translate_reg(fdt, r->gpio_node, 0, &address, &size) < 0 ||
      raspi4b_bus_dtb_u32(fdt, r->gpio_node, "#gpio-cells", &cells) < 0 ||
      cells != 2u)
    {
      return -EINVAL;
    }
  r->gpio_base = address;
  r->gpio_size = size;
  p = dtb_property(fdt, r->gpio_node, "gpio-controller", &length);
  if (p == NULL || length != 0)
    {
      return -EINVAL;
    }
  struct raspi4b_bus_dtb_s pin =
    {.node = r->node, .gpio_node = r->gpio_node, .base = r->base,
     .size = r->size};
  ret = raspi4b_bus_dtb_pins(fdt, &pin, RASPI4B_PWM_CHANNELS);
  if (ret < 0)
    {
      return ret;
    }
  if (!pin.pin_count || pin.pin_count > 2)
    {
      return -EINVAL;
    }
  for (unsigned int i = 0; i < pin.pin_count; i++)
    {
      unsigned int route;
      for (route = 0; route < sizeof(g_routes) / sizeof(g_routes[0]); route++)
        {
          const struct route_s *candidate = &g_routes[route];
          if (candidate->instance == r->instance &&
              candidate->pin == pin.pins[i].pin &&
              candidate->function == pin.pins[i].function)
            {
              break;
            }
        }
      if (route == sizeof(g_routes) / sizeof(g_routes[0]))
        {
          return -ENOTSUP;
        }
      unsigned int channel = g_routes[route].channel;
      if (r->channel_mask & (1u << channel))
        {
          return -EINVAL;
        }
      r->pins[channel] = pin.pins[i];
      r->channel_mask |= 1u << channel;
    }
  int soc = dtb_path_offset(fdt, "/soc");
  return soc < 0 ? -EINVAL : raspi4b_bus_dtb_conflicts(fdt, soc, &pin);
}

int raspi4b_pwm_resources(const void *fdt, unsigned int fdt_size,
                           unsigned int instance,
                           struct raspi4b_pwm_resources_s *resources)
{
  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  if (instance > 1u)
    {
      return -ENOTSUP;
    }
  if (raspi4b_bus_dtb_compatible(fdt, 0, "raspberrypi,4-model-b") != 1)
    {
      return -ENODEV;
    }
  struct raspi4b_pwm_resources_s r = {.instance = instance};
  int ret = controller(fdt, instance, &r);
  if (ret == 0)
    {
      ret = resolve_clock(fdt, &r);
    }
  if (ret == 0)
    {
      int length;
      const void *p = dtb_property(fdt, r.node, "dmas", &length);
      if (p != NULL)
        {
          ret = -ENOTSUP;
        }
    }
  if (ret == 0)
    {
      ret = pins(fdt, &r);
    }
  if (ret == 0)
    {
      *resources = r;
    }
  return ret;
}
