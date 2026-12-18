/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_resources.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"

#include "raspi4b_i2c_resources.h"
#include "raspi4b_bus_dtb.h"

#define VPU_CLOCK 20u
#define BSC_IRQ   149u

struct bus_s
{
  unsigned int id;
  const char *path;
  uint32_t offset;
  uint32_t maximum_size;
};

static const struct bus_s g_buses[] =
{
  { 0, "/soc/i2c@7e205000", 0x205000, 0x200 },
  { 1, "/soc/i2c@7e804000", 0x804000, 0x1000 },
  { 3, "/soc/i2c@7e205600", 0x205600, 0x200 },
  { 4, "/soc/i2c@7e205800", 0x205800, 0x200 },
  { 5, "/soc/i2c@7e205a00", 0x205a00, 0x200 },
  { 6, "/soc/i2c@7e205c00", 0x205c00, 0x200 }
};

struct pair_s
{
  unsigned int bus;
  uint8_t sda;
  uint8_t function;
};

/* BCM2711 functions, as described by the board's pinctrl groups.
 * Each SDA has the following GPIO as SCL. GPIO0/1 and non-header pins are
 * described here, but this is not permission to take them from firmware.
 */
static const struct pair_s g_pairs[] =
{
  { 0, 0, 4 }, { 0, 28, 4 }, { 0, 44, 5 }, { 0, 46, 4 },
  { 1, 2, 4 }, { 1, 44, 6 }, { 1, 46, 5 },
  { 3, 2, 2 }, { 3, 4, 2 }, { 4, 6, 2 }, { 4, 8, 2 },
  { 5, 10, 2 }, { 5, 12, 2 }, { 6, 0, 2 }, { 6, 22, 2 }
};

int raspi4b_i2c_resources(const void *fdt, unsigned int fdt_size,
                           unsigned int bus,
                           struct raspi4b_i2c_resources_s *resources)
{
  struct raspi4b_i2c_resources_s r = { 0 };
  const struct bus_s *selected = NULL;
  const unsigned char *p;
  unsigned long long address;
  unsigned long long size;
  unsigned int flags;
  unsigned int i;
  uint32_t value;
  int length;
  int soc;
  int ret;
  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  for (i = 0; i < sizeof(g_buses) / sizeof(g_buses[0]); i++)
    {
      if (bus == g_buses[i].id)
        {
          selected = &g_buses[i];
        }
    }
  if (selected == NULL)
    {
      return -ENOTSUP;
    }
  if (raspi4b_bus_dtb_compatible(fdt, 0, "raspberrypi,4-model-b") != 1)
    {
      return -ENODEV;
    }
  r.bus = bus;
  r.node = dtb_path_offset(fdt, selected->path);
  soc = dtb_path_offset(fdt, "/soc");
  if (r.node < 0 || soc < 0 || dtb_parent(fdt, r.node) != soc ||
      raspi4b_bus_dtb_compatible(fdt, r.node, "brcm,bcm2711-i2c") != 1 ||
      raspi4b_bus_dtb_compatible(fdt, soc, "simple-bus") != 1)
    {
      return -ENODEV;
    }
  ret = raspi4b_bus_dtb_available(fdt, r.node);
  if (ret < 0)
    {
      return ret;
    }
  if (dtb_address_cells(fdt, soc) != 1 || dtb_size_cells(fdt, soc) != 1 ||
      raspi4b_bus_dtb_u32(fdt, r.node, "#address-cells", &value) < 0 || value != 1 ||
      raspi4b_bus_dtb_u32(fdt, r.node, "#size-cells", &value) < 0 || value != 0 ||
      dtb_translate_reg(fdt, r.node, 0, &address, &size) < 0 ||
      address != CONFIG_DEVICEIO_BASEADDR + (uint64_t)selected->offset ||
      size < 0x20 || size > selected->maximum_size ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR))
    {
      return -EINVAL;
    }
  r.base = address;
  r.size = size;
  if (dtb_reg(fdt, r.node, 1, &address, &size) != DTB_ERR_NOTFOUND ||
      dtb_gicv2_interrupt(fdt, r.node, 0, &r.irq, &flags) < 0 ||
      r.irq != BSC_IRQ || flags != 4 ||
      dtb_gicv2_interrupt(fdt, r.node, 1, &i, &flags) != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  ret = raspi4b_bus_dtb_provider(fdt, "/soc/cprman@7e101000", "brcm,bcm2711-cprman",
                          0x101000, 0x2000, &r.clock_node);
  if (ret < 0)
    {
      return ret;
    }
  if (raspi4b_bus_dtb_u32(fdt, r.clock_node, "#clock-cells", &value) < 0 || value != 1)
    {
      return -EINVAL;
    }
  p = dtb_property(fdt, r.node, "clocks", &length);
  if (p == NULL || length != 8 ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p)) != r.clock_node ||
      raspi4b_bus_dtb_be32(p + 4) != VPU_CLOCK)
    {
      return -EINVAL;
    }
  r.clock_id = VPU_CLOCK;
  p = dtb_property(fdt, r.node, "clock-frequency", &length);
  if (p == NULL && length == DTB_ERR_NOTFOUND)
    {
      r.frequency = 100000;
    }
  else if (p == NULL || length != 4 || raspi4b_bus_dtb_be32(p) == 0 || raspi4b_bus_dtb_be32(p) > 400000)
    {
      return -EINVAL;
    }
  else
    {
      r.frequency = raspi4b_bus_dtb_be32(p);
    }
  ret = raspi4b_bus_dtb_provider(fdt, "/soc/gpio@7e200000", "brcm,bcm2711-gpio",
                          0x200000, 0xb4, &r.gpio_node);
  if (ret < 0)
    {
      return ret;
    }
  if (dtb_translate_reg(fdt, r.gpio_node, 0, &address, &size) < 0 ||
      raspi4b_bus_dtb_u32(fdt, r.gpio_node, "#gpio-cells", &value) < 0 || value != 2)
    {
      return -EINVAL;
    }
  r.gpio_base = address;
  r.gpio_size = size;
  p = dtb_property(fdt, r.gpio_node, "gpio-controller", &length);
  if (p == NULL || length != 0)
    {
      return -EINVAL;
    }
  struct raspi4b_bus_dtb_s bus_pins =
    { .node = r.node, .gpio_node = r.gpio_node, .base = r.base, .size = r.size };
  ret = raspi4b_bus_dtb_pins(fdt, &bus_pins, 2);
  if (ret < 0) { return ret; }
  if (bus_pins.pin_count != 2) { return -EINVAL; }
  for (i = 0; i < 2; i++)
    {
      const struct raspi4b_bus_pin_s *pin = &bus_pins.pins[i];
      r.pins[i] = (struct raspi4b_i2c_pin_s)
        { pin->pin, pin->function, pin->pull, pin->pull_present };
    }
  if (r.pins[0].pin > r.pins[1].pin)
    {
      struct raspi4b_i2c_pin_s swap = r.pins[0];
      r.pins[0] = r.pins[1];
      r.pins[1] = swap;
    }
  for (i = 0; i < sizeof(g_pairs) / sizeof(g_pairs[0]); i++)
    {
      if (g_pairs[i].bus == bus && r.pins[0].pin == g_pairs[i].sda &&
          r.pins[1].pin == g_pairs[i].sda + 1 &&
          r.pins[0].function == g_pairs[i].function &&
          r.pins[1].function == g_pairs[i].function)
        {
          break;
        }
    }
  if (i == sizeof(g_pairs) / sizeof(g_pairs[0]))
    {
      return -ENOTSUP;
    }
  ret = raspi4b_bus_dtb_conflicts(fdt, soc, &bus_pins);
  if (ret == 0)
    {
      *resources = r;
    }
  return ret;
}
