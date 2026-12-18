/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_spi_resources.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"
#include "raspi4b_spi_resources.h"

struct controller_s
{
  unsigned int bus;
  const char *path;
  uint32_t offset;
};

static const struct controller_s g_controllers[] =
{
  {0, "/soc/spi@7e204000", 0x204000},
  {3, "/soc/spi@7e204600", 0x204600},
  {4, "/soc/spi@7e204800", 0x204800},
  {5, "/soc/spi@7e204a00", 0x204a00},
  {6, "/soc/spi@7e204c00", 0x204c00}
};

struct route_s
{
  uint8_t bus, pin, function, signal;
};

/* Official BCM2711 table 94. Non-header routes describe SoC wiring only,
 * never permission to take pins from firmware, RGMII, SD or another owner.
 * SPI3..6 CS1 uses ALT5, unlike their ALT3 data/CS0 routes.
 */
static const struct route_s g_routes[] =
{
  {0,9,4,0}, {0,37,4,0}, {0,40,3,0},
  {0,10,4,1}, {0,38,4,1}, {0,41,3,1},
  {0,11,4,2}, {0,39,4,2}, {0,42,3,2},
  {0,8,4,3}, {0,36,4,3}, {0,43,3,3},
  {0,7,4,4}, {0,35,4,4}, {0,44,3,4},
  {3,1,7,0}, {3,2,7,1}, {3,3,7,2}, {3,0,7,3}, {3,24,2,4},
  {4,5,7,0}, {4,6,7,1}, {4,7,7,2}, {4,4,7,3}, {4,25,2,4},
  {5,13,7,0}, {5,14,7,1}, {5,15,7,2}, {5,12,7,3}, {5,26,2,4},
  {6,19,7,0}, {6,20,7,1}, {6,21,7,2}, {6,18,7,3}, {6,27,2,4}
};

static int boolean(const void *fdt, int node, const char *name, bool *value)
{
  int length;
  const void *p = dtb_property(fdt, node, name, &length);
  if (p == NULL && length == DTB_ERR_NOTFOUND) { *value = false; return 0; }
  if (p == NULL || length != 0) { return -EINVAL; }
  *value = true;
  return 0;
}

static int chip_selects(const void *fdt, struct raspi4b_spi_resources_s *r)
{
  int length;
  const unsigned char *p = dtb_property(fdt, r->node, "num-cs", &length);
  if (p == NULL && length == DTB_ERR_NOTFOUND) { r->num_cs = 2; }
  else if (p == NULL || length != 4) { return -EINVAL; }
  else { r->num_cs = raspi4b_bus_dtb_be32(p); }
  if (!r->num_cs || r->num_cs > 2) { return -ENOTSUP; }
  p = dtb_property(fdt, r->node, "cs-gpios", &length);
  if (p == NULL) { return length == DTB_ERR_NOTFOUND ? 0 : -EINVAL; }
  if (length <= 0 || length % 4 || (unsigned int)length > r->num_cs * 4u)
    { return -ENOTSUP; }
  for (int i = 0; i < length; i += 4)
    {
      /* A zero phandle is the native-CS placeholder. Never reinterpret
       * nonzero GPIO specifiers as native controller chip selects.
       */
      if (raspi4b_bus_dtb_be32(p + i)) { return -ENOTSUP; }
    }
  return 0;
}

static int controller_options(const void *fdt, int node)
{
  bool present;
  int ret = boolean(fdt, node, "spi-slave", &present);
  if (ret < 0) { return ret; }
  if (present) { return -ENOTSUP; }
  ret = boolean(fdt, node, "spi-controller", &present);
  if (ret < 0) { return ret; }
  int property;
  for (property = dtb_first_property(fdt, node); property >= 0;
       property = dtb_next_property(fdt, property))
    {
      const char *name;
      int length;
      if (dtb_property_by_offset(fdt, property, &name, &length) == NULL)
        { return -EINVAL; }
      if (strncmp(name, "spi-", 4) == 0 &&
          strcmp(name, "spi-controller") && strcmp(name, "spi-slave"))
        { return -ENOTSUP; }
    }
  return property == DTB_ERR_NOTFOUND ? 0 : -EINVAL;
}

static int device(const void *fdt, int node,
                  struct raspi4b_spi_resources_s *r)
{
  uint32_t cs, frequency;
  if (raspi4b_bus_dtb_u32(fdt, node, "reg", &cs) < 0 ||
      raspi4b_bus_dtb_u32(fdt, node, "spi-max-frequency", &frequency) < 0 ||
      !frequency) { return -EINVAL; }
  if (cs >= r->num_cs || (r->device_mask & (1u << cs))) { return -EINVAL; }
  int length;
  const char *names = dtb_property(fdt, node, "compatible", &length);
  if (names == NULL || length < 2 || names[length - 1] != '\0')
    { return -EINVAL; }
  for (int offset = 0; offset < length;)
    {
      if (!names[offset]) { return -EINVAL; }
      offset += strlen(names + offset) + 1;
    }
  for (int property = dtb_first_property(fdt, node); ;)
    {
      if (property == DTB_ERR_NOTFOUND) { break; }
      const char *name;
      if (property < 0 ||
          dtb_property_by_offset(fdt, property, &name, &length) == NULL)
        { return -EINVAL; }
      if (strncmp(name, "spi-", 4) == 0 &&
          strcmp(name, "spi-max-frequency") &&
          strcmp(name, "spi-cpol") && strcmp(name, "spi-cpha"))
        {
          if (!strcmp(name, "spi-rx-bus-width") ||
              !strcmp(name, "spi-tx-bus-width"))
            {
              uint32_t width;
              if (raspi4b_bus_dtb_u32(fdt, node, name, &width) < 0)
                { return -EINVAL; }
              if (width != 1) { return -ENOTSUP; }
            }
          else { return -ENOTSUP; }
        }
      property = dtb_next_property(fdt, property);
    }
  bool cpol, cpha;
  int ret = boolean(fdt, node, "spi-cpol", &cpol);
  if (ret == 0) { ret = boolean(fdt, node, "spi-cpha", &cpha); }
  if (ret != 0) { return ret; }
  r->devices[cs] = (struct raspi4b_spi_device_s)
    {node, frequency, (cpol ? 2u : 0u) | (cpha ? 1u : 0u)};
  r->device_mask |= 1u << cs;
  return 0;
}

static int routes(struct raspi4b_spi_resources_s *r,
                   const struct raspi4b_bus_dtb_s *pins)
{
  if (pins->pin_count < 4 || pins->pin_count > RASPI4B_SPI_SIGNAL_COUNT)
    { return -EINVAL; }
  for (unsigned int p = 0; p < pins->pin_count; p++)
    {
      const struct raspi4b_bus_pin_s *pin = &pins->pins[p];
      unsigned int route;
      for (route = 0; route < sizeof(g_routes) / sizeof(g_routes[0]); route++)
        {
          const struct route_s *t = &g_routes[route];
          if (t->bus == r->bus && t->pin == pin->pin &&
              t->function == pin->function) { break; }
        }
      if (route == sizeof(g_routes) / sizeof(g_routes[0])) { return -ENOTSUP; }
      unsigned int signal = g_routes[route].signal;
      if (r->signal_mask & (1u << signal)) { return -EINVAL; }
      r->signals[signal] = *pin;
      r->signal_mask |= 1u << signal;
    }
  unsigned int required = 7u | (r->device_mask << RASPI4B_SPI_CS0);
  return (r->signal_mask & required) == required ? 0 : -EINVAL;
}

int raspi4b_spi_resources(const void *fdt, unsigned int fdt_size,
                           unsigned int bus,
                           struct raspi4b_spi_resources_s *resources)
{
  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    { return -EINVAL; }
  const struct controller_s *controller = NULL;
  for (unsigned int i = 0; i < sizeof(g_controllers) / sizeof(g_controllers[0]); i++)
    { if (g_controllers[i].bus == bus) { controller = &g_controllers[i]; } }
  if (controller == NULL) { return -ENOTSUP; }
  if (raspi4b_bus_dtb_compatible(fdt, 0, "raspberrypi,4-model-b") != 1)
    { return -ENODEV; }
  struct raspi4b_spi_resources_s r = {.bus = bus};
  r.devices[0].node = -1;
  r.devices[1].node = -1;
  r.node = dtb_path_offset(fdt, controller->path);
  int soc = dtb_path_offset(fdt, "/soc");
  if (r.node < 0 || soc < 0 || dtb_parent(fdt, r.node) != soc ||
      raspi4b_bus_dtb_compatible(fdt, soc, "simple-bus") != 1 ||
      (raspi4b_bus_dtb_compatible(fdt, r.node, "brcm,bcm2835-spi") != 1 &&
       raspi4b_bus_dtb_compatible(fdt, r.node, "brcm,bcm2711-spi") != 1))
    { return -ENODEV; }
  int ret = raspi4b_bus_dtb_available(fdt, r.node);
  if (ret < 0) { return ret; }
  ret = controller_options(fdt, r.node);
  if (ret < 0) { return ret; }
  uint32_t value;
  unsigned long long address, size;
  if (dtb_address_cells(fdt, soc) != 1 || dtb_size_cells(fdt, soc) != 1 ||
      raspi4b_bus_dtb_u32(fdt, r.node, "#address-cells", &value) < 0 || value != 1 ||
      raspi4b_bus_dtb_u32(fdt, r.node, "#size-cells", &value) < 0 || value != 0 ||
      dtb_translate_reg(fdt, r.node, 0, &address, &size) < 0 ||
      address != CONFIG_DEVICEIO_BASEADDR + (uint64_t)controller->offset ||
      size < 0x18u || size > 0x200u ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR))
    { return -EINVAL; }
  r.base = address;
  r.size = size;
  unsigned int irq, flags;
  if (dtb_reg(fdt, r.node, 1, &address, &size) != DTB_ERR_NOTFOUND ||
      dtb_gicv2_interrupt(fdt, r.node, 0, &r.irq, &flags) < 0 ||
      r.irq != 150u || flags != 4 ||
      dtb_gicv2_interrupt(fdt, r.node, 1, &irq, &flags) != DTB_ERR_NOTFOUND)
    { return -EINVAL; }
  ret = raspi4b_bus_dtb_provider(fdt, "/soc/cprman@7e101000",
    "brcm,bcm2711-cprman", 0x101000, 0x2000, &r.clock_node);
  if (ret < 0) { return ret; }
  int length;
  const unsigned char *p = dtb_property(fdt, r.node, "clocks", &length);
  if (raspi4b_bus_dtb_u32(fdt, r.clock_node, "#clock-cells", &value) < 0 ||
      value != 1 || p == NULL || length != 8 ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p)) != r.clock_node ||
      raspi4b_bus_dtb_be32(p + 4) != 20u) { return -EINVAL; }
  r.clock_id = 20;
  ret = raspi4b_bus_dtb_provider(fdt, "/soc/gpio@7e200000",
    "brcm,bcm2711-gpio", 0x200000, 0xb4, &r.gpio_node);
  if (ret < 0) { return ret; }
  if (dtb_translate_reg(fdt, r.gpio_node, 0, &address, &size) < 0 ||
      raspi4b_bus_dtb_u32(fdt, r.gpio_node, "#gpio-cells", &value) < 0 ||
      value != 2) { return -EINVAL; }
  r.gpio_base = address;
  r.gpio_size = size;
  p = dtb_property(fdt, r.gpio_node, "gpio-controller", &length);
  if (p == NULL || length != 0) { return -EINVAL; }
  ret = chip_selects(fdt, &r);
  if (ret < 0) { return ret; }
  int child;
  for (child = dtb_first_child(fdt, r.node); child >= 0;
       child = dtb_next_child(fdt, child))
    {
      ret = raspi4b_bus_dtb_available(fdt, child);
      if (ret == -ENODEV) { continue; }
      if (ret == 0) { ret = device(fdt, child, &r); }
      if (ret < 0) { return ret; }
    }
  if (child != DTB_ERR_NOTFOUND) { return -EINVAL; }
  if (!r.device_mask) { return -ENODEV; }
  struct raspi4b_bus_dtb_s pins =
    {.node = r.node, .gpio_node = r.gpio_node, .base = r.base, .size = r.size};
  ret = raspi4b_bus_dtb_pins(fdt, &pins, RASPI4B_SPI_SIGNAL_COUNT);
  if (ret == 0) { ret = routes(&r, &pins); }
  if (ret == 0) { ret = raspi4b_bus_dtb_conflicts(fdt, soc, &pins); }
  if (ret == 0) { *resources = r; }
  return ret;
}
